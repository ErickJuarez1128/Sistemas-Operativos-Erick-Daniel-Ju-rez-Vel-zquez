#include "vfs.h"
#include <limits.h>

/* Posicionarse en un inodo especifico */

static int posicionar_inodo(FILE *disco,
                            const Superbloque *sb,
                            uint32_t numero_inodo) {

    if (numero_inodo >= sb->total_inodos) {
        return -1;
    }

    uint64_t posicion =
        (uint64_t)sb->inicio_tabla_inodos * TAM_BLOQUE
        + (uint64_t)numero_inodo * sizeof(Inodo);

    uint64_t limite =
        (uint64_t)sb->inicio_directorio * TAM_BLOQUE;

    if (posicion > LONG_MAX ||
        posicion + sizeof(Inodo) > limite) {
        return -1;
    }

    return fseek(disco, (long)posicion, SEEK_SET);
}

/* Leer un inodo */

int leer_inodo(FILE *disco,
               const Superbloque *sb,
               uint32_t numero_inodo,
               Inodo *inodo) {

    if (posicionar_inodo(disco, sb,
                         numero_inodo) != 0) {
        return -1;
    }

    if (fread(inodo, sizeof(Inodo), 1, disco) != 1) {
        return -1;
    }

    return 0;
}

/* Escribir un inodo */

int escribir_inodo(FILE *disco,
                   const Superbloque *sb,
                   uint32_t numero_inodo,
                   const Inodo *inodo) {

    if (posicionar_inodo(disco, sb,
                         numero_inodo) != 0) {
        return -1;
    }

    if (fwrite(inodo, sizeof(Inodo), 1, disco) != 1) {
        return -1;
    }

    return 0;
}

/* Inicializar un nuevo inodo */

void inicializar_inodo(Inodo *inodo) {

    memset(inodo, 0, sizeof(Inodo));

    inodo->ocupado = 1;
    inodo->fecha_creacion = (int64_t)time(NULL);
}

/* Limpiar el contenido de un inodo */

int limpiar_inodo(FILE *disco,
                  const Superbloque *sb,
                  uint32_t numero_inodo) {

    Inodo inodo;

    memset(&inodo, 0, sizeof(Inodo));

    return escribir_inodo(disco, sb,
                          numero_inodo, &inodo);
}


/* Validar un bloque reservado del area de datos */

static int bloque_valido(
    FILE *disco,
    const Superbloque *sb,
    uint32_t bloque) {

    if (bloque < sb->inicio_datos ||
        bloque >= sb->total_bloques) {
        return 0;
    }

    return bitmap_leer(
        disco,
        sb->inicio_bitmap_datos,
        bloque - sb->inicio_datos
    ) == 1;
}

/* Obtener el bloque fisico de un archivo */

int64_t obtener_bloque_archivo(
    FILE *disco,
    const Superbloque *sb,
    const Inodo *inodo,
    uint32_t bloque_logico) {

    if (inodo->ocupado != 1) {
        return -1;
    }

    /* Direccionamiento directo */

    if (bloque_logico < NUM_DIRECTOS) {

        uint32_t bloque =
            inodo->directos[bloque_logico];

        if (!bloque_valido(disco, sb, bloque)) {
            return -1;
        }

        return bloque;
    }

    /* Direccionamiento indirecto simple */

    if (bloque_logico < LIMITE_INDIRECTO_SIMPLE) {

        if (!bloque_valido(
                disco, sb, inodo->indirecto_simple)) {
            return -1;
        }

        uint32_t apuntadores[APUNTADORES_POR_BLOQUE];

        if (leer_bloque(
                disco,
                sb,
                inodo->indirecto_simple,
                apuntadores) != 0) {
            return -1;
        }

        uint32_t indice =
            bloque_logico - NUM_DIRECTOS;

        uint32_t bloque = apuntadores[indice];

        if (!bloque_valido(disco, sb, bloque)) {
            return -1;
        }

        return bloque;
    }

    /* Direccionamiento indirecto doble */

if (bloque_logico < LIMITE_INDIRECTO_DOBLE) {

    uint32_t desplazamiento =
        bloque_logico - LIMITE_INDIRECTO_SIMPLE;

    uint32_t indice1 =
        desplazamiento / APUNTADORES_POR_BLOQUE;

    uint32_t indice2 =
        desplazamiento % APUNTADORES_POR_BLOQUE;

    uint32_t nivel1[APUNTADORES_POR_BLOQUE];
    uint32_t nivel2[APUNTADORES_POR_BLOQUE];

    /* Validar el primer nivel */

    if (!bloque_valido(
            disco, sb, inodo->indirecto_doble)) {
        return -1;
    }

    /* Leer el primer nivel */

    if (leer_bloque(
            disco, sb,
            inodo->indirecto_doble,
            nivel1) != 0) {
        return -1;
    }

    uint32_t bloque_nivel2 = nivel1[indice1];

    /* Validar el segundo nivel */

    if (!bloque_valido(
            disco, sb, bloque_nivel2)) {
        return -1;
    }

    /* Leer el segundo nivel */

    if (leer_bloque(
            disco, sb,
            bloque_nivel2,
            nivel2) != 0) {
        return -1;
    }

    /* Recuperar el bloque de datos */

    uint32_t bloque = nivel2[indice2];

    if (!bloque_valido(disco, sb, bloque)) {
        return -1;
    }

    return bloque;
}

/* Bloque logico fuera de los limites */

return -1;
}

/* Asignar un bloque a un archivo */

int64_t asignar_bloque_archivo(
    FILE *disco,
    Superbloque *sb,
    Inodo *inodo,
    uint32_t bloque_logico) {

    if (inodo->ocupado != 1) {
        return -1;
    }

    /* Direccionamiento directo */

    if (bloque_logico < NUM_DIRECTOS) {

        if (inodo->directos[bloque_logico] != 0) {

            return obtener_bloque_archivo(
                disco, sb, inodo, bloque_logico
            );
        }

        int64_t bloque = reservar_bloque(disco, sb);

        if (bloque < 0) {
            return -1;
        }

        inodo->directos[bloque_logico] =
            (uint32_t)bloque;

        inodo->bloques_datos++;

        return bloque;
    }

    /* Direccionamiento indirecto simple */

    if (bloque_logico < LIMITE_INDIRECTO_SIMPLE) {

        int nuevo_indirecto = 0;

        /* Reservar bloque de indices si no existe */

        if (inodo->indirecto_simple == 0) {

            int64_t bloque_indices =
                reservar_bloque(disco, sb);

            if (bloque_indices < 0) {
                return -1;
            }

            inodo->indirecto_simple =
                (uint32_t)bloque_indices;

            nuevo_indirecto = 1;
        }

        uint32_t apuntadores[APUNTADORES_POR_BLOQUE];

        if (!bloque_valido(
                disco, sb, inodo->indirecto_simple)) {
            goto error_indirecto;
        }

        /* Leer el bloque de indices */

        if (leer_bloque(
                disco,
                sb,
                inodo->indirecto_simple,
                apuntadores) != 0) {
            goto error_indirecto;
        }

        uint32_t indice =
            bloque_logico - NUM_DIRECTOS;

        /* Evitar asignaciones duplicadas */

        if (apuntadores[indice] != 0) {

            return obtener_bloque_archivo(
                disco, sb, inodo, bloque_logico
            );
        }

        /* Reservar el bloque de datos */

        int64_t bloque = reservar_bloque(disco, sb);

        if (bloque < 0) {
            goto error_indirecto;
        }

        apuntadores[indice] = (uint32_t)bloque;

        /* Guardar el bloque de indices actualizado */

        if (escribir_bloque(
                disco,
                sb,
                inodo->indirecto_simple,
                apuntadores) != 0) {

            liberar_bloque(
                disco, sb, (uint32_t)bloque
            );

            goto error_indirecto;
        }

        inodo->bloques_datos++;

        return bloque;

error_indirecto:

        if (nuevo_indirecto) {

            if (liberar_bloque(
                    disco,
                    sb,
                    inodo->indirecto_simple) == 0) {

                inodo->indirecto_simple = 0;
            }
        }

        return -1;
    }

  /* Direccionamiento indirecto doble */

if (bloque_logico < LIMITE_INDIRECTO_DOBLE) {

    uint32_t desplazamiento =
        bloque_logico - LIMITE_INDIRECTO_SIMPLE;

    uint32_t indice1 =
        desplazamiento / APUNTADORES_POR_BLOQUE;

    uint32_t indice2 =
        desplazamiento % APUNTADORES_POR_BLOQUE;

    uint32_t nivel1[APUNTADORES_POR_BLOQUE];
    uint32_t nivel2[APUNTADORES_POR_BLOQUE];

    int nuevo_nivel1 = 0;
    int nuevo_nivel2 = 0;

    uint32_t bloque_nivel2 = 0;

    int64_t bloque_datos = -1;

    /* Reservar el primer nivel si no existe */

    if (inodo->indirecto_doble == 0) {

        int64_t bloque = reservar_bloque(disco, sb);

        if (bloque < 0) {
            return -1;
        }

        inodo->indirecto_doble = (uint32_t)bloque;

        nuevo_nivel1 = 1;
    }

    /* Validar y leer el primer nivel */

    if (!bloque_valido(
            disco, sb, inodo->indirecto_doble)) {
        goto error_doble;
    }

    if (leer_bloque(
            disco, sb,
            inodo->indirecto_doble,
            nivel1) != 0) {
        goto error_doble;
    }

    bloque_nivel2 = nivel1[indice1];

    /* Reservar el segundo nivel si no existe */

    if (bloque_nivel2 == 0) {

        int64_t bloque = reservar_bloque(disco, sb);

        if (bloque < 0) {
            goto error_doble;
        }

        bloque_nivel2 = (uint32_t)bloque;

        nuevo_nivel2 = 1;
    }

    /* Validar y leer el segundo nivel */

    if (!bloque_valido(
            disco, sb, bloque_nivel2)) {
        goto error_doble;
    }

    if (leer_bloque(
            disco, sb,
            bloque_nivel2,
            nivel2) != 0) {
        goto error_doble;
    }

    /* Evitar asignaciones duplicadas */

    if (nivel2[indice2] != 0) {

        return obtener_bloque_archivo(
            disco, sb, inodo, bloque_logico
        );
    }

    /* Reservar el bloque de datos */

    bloque_datos = reservar_bloque(disco, sb);

    if (bloque_datos < 0) {
        goto error_doble;
    }

    nivel2[indice2] = (uint32_t)bloque_datos;

    /* Guardar el segundo nivel */

    if (escribir_bloque(
            disco, sb,
            bloque_nivel2,
            nivel2) != 0) {
        goto error_doble;
    }

    /* Conectar el segundo nivel con el primero */

    if (nuevo_nivel2) {

        nivel1[indice1] = bloque_nivel2;

        if (escribir_bloque(
                disco, sb,
                inodo->indirecto_doble,
                nivel1) != 0) {
            goto error_doble;
        }
    }

    /* Actualizar el contador de bloques de datos */

    inodo->bloques_datos++;

    return bloque_datos;

error_doble:

    /* Recuperacion basica de recursos */

    if (bloque_datos >= 0) {

        liberar_bloque(
            disco, sb, (uint32_t)bloque_datos
        );
    }

    if (nuevo_nivel2) {

        liberar_bloque(
            disco, sb, bloque_nivel2
        );
    }

    if (nuevo_nivel1) {

        if (liberar_bloque(
                disco, sb,
                inodo->indirecto_doble) == 0) {

            inodo->indirecto_doble = 0;
        }
    }

    return -1;
}

/* Bloque logico fuera de los limites */

return -1;
}




/* Liberar todos los bloques asociados a un archivo */

int liberar_bloques_archivo(
    FILE *disco,
    Superbloque *sb,
    Inodo *inodo) {

    if (inodo->ocupado != 1) {
        return -1;
    }

    uint32_t nivel1[APUNTADORES_POR_BLOQUE];
    uint32_t nivel2[APUNTADORES_POR_BLOQUE];

    /* 1. Liberar bloques directos */

    for (uint32_t i = 0; i < NUM_DIRECTOS; i++) {

        if (inodo->directos[i] != 0) {

            if (liberar_bloque(
                    disco,
                    sb,
                    inodo->directos[i]) != 0) {
                return -1;
            }

            inodo->directos[i] = 0;
            inodo->bloques_datos--;
        }
    }

    /* 2. Liberar indirecto simple */

    if (inodo->indirecto_simple != 0) {

        if (!bloque_valido(
                disco, sb,
                inodo->indirecto_simple)) {
            return -1;
        }

        if (leer_bloque(
                disco,
                sb,
                inodo->indirecto_simple,
                nivel1) != 0) {
            return -1;
        }

        for (uint32_t i = 0;
             i < APUNTADORES_POR_BLOQUE; i++) {

            if (nivel1[i] != 0) {

                if (liberar_bloque(
                        disco, sb,
                        nivel1[i]) != 0) {
                    return -1;
                }

                nivel1[i] = 0;
                inodo->bloques_datos--;

                if (escribir_bloque(
                        disco, sb,
                        inodo->indirecto_simple,
                        nivel1) != 0) {
                    return -1;
                }
            }
        }

        /* Liberar bloque de indices */

        if (liberar_bloque(
                disco,
                sb,
                inodo->indirecto_simple) != 0) {
            return -1;
        }

        inodo->indirecto_simple = 0;
    }

    /* 3. Liberar indirecto doble */

    if (inodo->indirecto_doble != 0) {

        if (!bloque_valido(
                disco, sb,
                inodo->indirecto_doble)) {
            return -1;
        }

        if (leer_bloque(
                disco,
                sb,
                inodo->indirecto_doble,
                nivel1) != 0) {
            return -1;
        }

        for (uint32_t i = 0;
             i < APUNTADORES_POR_BLOQUE; i++) {

            if (nivel1[i] == 0) {
                continue;
            }

            if (!bloque_valido(
                    disco, sb, nivel1[i])) {
                return -1;
            }

            if (leer_bloque(
                    disco,
                    sb,
                    nivel1[i],
                    nivel2) != 0) {
                return -1;
            }

            /* Liberar bloques de datos */

            for (uint32_t j = 0;
                 j < APUNTADORES_POR_BLOQUE; j++) {

                if (nivel2[j] != 0) {

                    if (liberar_bloque(
                            disco, sb,
                            nivel2[j]) != 0) {
                        return -1;
                    }

                    nivel2[j] = 0;
                    inodo->bloques_datos--;

                    if (escribir_bloque(
                            disco, sb,
                            nivel1[i],
                            nivel2) != 0) {
                        return -1;
                    }
                }
            }

            /* Liberar indices de segundo nivel */

            if (liberar_bloque(
                    disco, sb,
                    nivel1[i]) != 0) {
                return -1;
            }

            nivel1[i] = 0;

            if (escribir_bloque(
                    disco, sb,
                    inodo->indirecto_doble,
                    nivel1) != 0) {
                return -1;
            }
        }

        /* Liberar indices de primer nivel */

        if (liberar_bloque(
                disco,
                sb,
                inodo->indirecto_doble) != 0) {
            return -1;
        }

        inodo->indirecto_doble = 0;
    }

    /* Actualizar metadatos */

    inodo->tam_bytes = 0;
    inodo->bloques_datos = 0;

    return 0;
}