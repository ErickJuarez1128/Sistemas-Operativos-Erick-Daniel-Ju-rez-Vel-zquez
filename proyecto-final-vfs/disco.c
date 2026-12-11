#include "vfs.h"
#include <errno.h>
#include <ctype.h>
#include <limits.h>

/* Division con redondeo hacia arriba */

static uint64_t division_superior(uint64_t a, uint64_t b) {
    return a / b + (a % b != 0);
}

/* Crear y formatear el disco virtual */

int formatear_disco(const char *ruta, const char *tamano_mb) {

    char *fin;
    errno = 0;

    /* Validar el tamano solicitado */

    if (!isdigit((unsigned char)tamano_mb[0])) {
        printf("Error: tamano invalido.\n");
        return EXIT_FAILURE;
    }

    unsigned long long mb = strtoull(tamano_mb, &fin, 10);

    if (errno != 0 || *fin != '\0' || mb == 0 ||
        mb > UINT32_MAX / 1024ULL) {

        printf("Error: tamano invalido.\n");
        return EXIT_FAILURE;
    }

    uint64_t total_bytes = mb * 1024ULL * 1024ULL;
    uint32_t total_bloques = total_bytes / TAM_BLOQUE;

    /* Calcular las regiones del disco */

    uint32_t bloques_bitmap_inodos = 1;

    uint32_t bloques_bitmap_datos =
        division_superior(total_bloques, TAM_BLOQUE * 8);

    uint32_t bloques_tabla_inodos =
        division_superior(
            TOTAL_INODOS * sizeof(Inodo),
            TAM_BLOQUE
        );

    uint32_t bloques_directorio =
        division_superior(
            TOTAL_INODOS * sizeof(EntradaDirectorio),
            TAM_BLOQUE
        );

    uint32_t bloques_control =
        1 +
        bloques_bitmap_inodos +
        bloques_bitmap_datos +
        bloques_tabla_inodos +
        bloques_directorio;

    /* Verificar espacio disponible */

    if (total_bloques <= bloques_control) {
        printf("Error: espacio insuficiente.\n");
        return EXIT_FAILURE;
    }

    /* Inicializar el superbloque */

    Superbloque sb = {0};

    strcpy(sb.firma, FIRMA_MAGICA);

    sb.tam_bloque = TAM_BLOQUE;
    sb.total_bloques = total_bloques;
    sb.total_inodos = TOTAL_INODOS;

    sb.inodos_libres = TOTAL_INODOS;
    sb.bloques_libres = total_bloques - bloques_control;

    sb.inicio_bitmap_inodos = 1;
    sb.inicio_bitmap_datos = 2;

    sb.inicio_tabla_inodos =
        sb.inicio_bitmap_datos + bloques_bitmap_datos;

    sb.inicio_directorio =
        sb.inicio_tabla_inodos + bloques_tabla_inodos;

    sb.inicio_datos =
        sb.inicio_directorio + bloques_directorio;

    /* Verificar si el disco ya existe */

    FILE *archivo = fopen(ruta, "rb");

    if (archivo != NULL) {

        fclose(archivo);

        char respuesta[16];

        printf("El disco ya existe. Sobrescribir? (s/n): ");

        if (fgets(respuesta, sizeof(respuesta), stdin) == NULL ||
            (respuesta[0] != 's' && respuesta[0] != 'S')) {

            printf("Operacion cancelada.\n");
            return EXIT_FAILURE;
        }
    }

    /* Crear el archivo binario */

    archivo = fopen(ruta, "wb");

    if (archivo == NULL) {
        perror("Error al crear el disco");
        return EXIT_FAILURE;
    }

    /* Inicializar todos los bloques en ceros */

    unsigned char bloque[TAM_BLOQUE] = {0};

    for (uint32_t i = 0; i < total_bloques; i++) {

        if (fwrite(bloque, 1, TAM_BLOQUE, archivo)
            != TAM_BLOQUE) {

            perror("Error de escritura");
            fclose(archivo);
            return EXIT_FAILURE;
        }
    }

    /* Regresar al bloque cero */

    if (fseek(archivo, 0, SEEK_SET) != 0) {
        perror("Error de posicionamiento");
        fclose(archivo);
        return EXIT_FAILURE;
    }

    /* Escribir el superbloque */

    if (fwrite(&sb, sizeof(Superbloque), 1, archivo) != 1) {
        perror("Error al escribir el superbloque");
        fclose(archivo);
        return EXIT_FAILURE;
    }

    if (fclose(archivo) != 0) {
        perror("Error al cerrar el disco");
        return EXIT_FAILURE;
    }

    /* Mostrar resultados */

    printf("\nDisco virtual creado correctamente.\n");
    printf("Archivo: %s\n", ruta);
    printf("Tamano: %llu MB\n", mb);
    printf("Bloques totales: %u\n", sb.total_bloques);
    printf("Bloques libres: %u\n", sb.bloques_libres);
    printf("Inodos totales: %u\n", sb.total_inodos);
    printf("Inodos libres: %u\n", sb.inodos_libres);

    printf("\nDistribucion del disco:\n");
    printf("Superbloque:       0\n");
    printf("Bitmap de inodos:  %u\n", sb.inicio_bitmap_inodos);
    printf("Bitmap de datos:   %u\n", sb.inicio_bitmap_datos);
    printf("Tabla de inodos:   %u\n", sb.inicio_tabla_inodos);
    printf("Directorio raiz:   %u\n", sb.inicio_directorio);
    printf("Area de datos:     %u\n", sb.inicio_datos);

    return EXIT_SUCCESS;
}


/* Leer y validar el superbloque */

int leer_superbloque(FILE *disco, Superbloque *sb) {

    if (fseek(disco, 0, SEEK_SET) != 0) {
        return -1;
    }

    if (fread(sb, sizeof(Superbloque), 1, disco) != 1) {
        return -1;
    }

    if (memcmp(sb->firma, FIRMA_MAGICA,
               sizeof(sb->firma)) != 0) {
        return -1;
    }

    if (sb->tam_bloque != TAM_BLOQUE ||
        sb->total_inodos != TOTAL_INODOS ||
        sb->inicio_datos >= sb->total_bloques) {
        return -1;
    }

    return 0;
}

/* Escribir el superbloque */

int escribir_superbloque(FILE *disco,
                         const Superbloque *sb) {

    if (fseek(disco, 0, SEEK_SET) != 0) {
        return -1;
    }

    if (fwrite(sb, sizeof(Superbloque), 1, disco) != 1) {
        return -1;
    }

    return 0;
}

/* Posicionarse en un bloque especifico */

static int posicionar_bloque(FILE *disco,
                             const Superbloque *sb,
                             uint32_t numero_bloque) {

    if (numero_bloque >= sb->total_bloques) {
        return -1;
    }

    uint64_t posicion =
        (uint64_t)numero_bloque * TAM_BLOQUE;

    if (posicion > LONG_MAX) {
        return -1;
    }

    return fseek(disco, (long)posicion, SEEK_SET);
}

/* Leer un bloque completo */

int leer_bloque(FILE *disco,
                const Superbloque *sb,
                uint32_t numero_bloque,
                void *buffer) {

    if (posicionar_bloque(disco, sb,
                          numero_bloque) != 0) {
        return -1;
    }

    if (fread(buffer, 1, TAM_BLOQUE, disco)
        != TAM_BLOQUE) {
        return -1;
    }

    return 0;
}

/* Escribir un bloque completo */

int escribir_bloque(FILE *disco,
                    const Superbloque *sb,
                    uint32_t numero_bloque,
                    const void *buffer) {

    if (posicionar_bloque(disco, sb,
                          numero_bloque) != 0) {
        return -1;
    }

    if (fwrite(buffer, 1, TAM_BLOQUE, disco)
        != TAM_BLOQUE) {
        return -1;
    }

    return 0;
}