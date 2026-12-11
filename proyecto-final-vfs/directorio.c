#include "vfs.h"
#include <limits.h>

/* Calcular la posicion de una entrada */

static int64_t posicion_entrada(
    const Superbloque *sb,
    uint32_t indice) {

    if (indice >= TOTAL_ENTRADAS_DIRECTORIO) {
        return -1;
    }

    if (sb->inicio_directorio >= sb->inicio_datos) {
        return -1;
    }

    uint64_t inicio =
        (uint64_t)sb->inicio_directorio * TAM_BLOQUE;

    uint64_t posicion =
        inicio + (uint64_t)indice *
        sizeof(EntradaDirectorio);

    uint64_t limite =
        (uint64_t)sb->inicio_datos * TAM_BLOQUE;

    if (posicion + sizeof(EntradaDirectorio) > limite ||
        posicion > LONG_MAX) {
        return -1;
    }

    return (int64_t)posicion;
}


/* 1. Leer una entrada del directorio */

int leer_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    uint32_t indice,
    EntradaDirectorio *entrada) {

    int64_t posicion = posicion_entrada(sb, indice);

    if (posicion < 0) {
        return -1;
    }

    if (fseek(disco, (long)posicion, SEEK_SET) != 0) {
        return -1;
    }

    if (fread(
            entrada,
            sizeof(EntradaDirectorio),
            1,
            disco) != 1) {
        return -1;
    }

    return 0;
}


/* 2. Escribir una entrada del directorio */

int escribir_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    uint32_t indice,
    const EntradaDirectorio *entrada) {

    int64_t posicion = posicion_entrada(sb, indice);

    if (posicion < 0) {
        return -1;
    }

    if (fseek(disco, (long)posicion, SEEK_SET) != 0) {
        return -1;
    }

    if (fwrite(
            entrada,
            sizeof(EntradaDirectorio),
            1,
            disco) != 1) {
        return -1;
    }

    if (fflush(disco) != 0) {
        return -1;
    }

    return 0;
}


/* 3. Buscar un archivo por su nombre */

int64_t buscar_archivo(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre) {

    EntradaDirectorio entrada;

    if (nombre == NULL ||
        nombre[0] == '\0' ||
        strlen(nombre) >= MAX_NOMBRE) {
        return -2;
    }

    for (uint32_t i = 0;
         i < TOTAL_ENTRADAS_DIRECTORIO; i++) {

        if (leer_entrada_directorio(
                disco, sb, i, &entrada) != 0) {
            return -2;
        }

        if (entrada.nombre[0] == '\0') {
            continue;
        }

        if (memchr(entrada.nombre, '\0',
                   MAX_NOMBRE) == NULL) {
            return -2;
        }

        if (strcmp(entrada.nombre, nombre) == 0) {
            return i;
        }
    }

    return -1;
}


/* 4. Buscar una entrada disponible */

int64_t buscar_entrada_libre(
    FILE *disco,
    const Superbloque *sb) {

    EntradaDirectorio entrada;

    for (uint32_t i = 0;
         i < TOTAL_ENTRADAS_DIRECTORIO; i++) {

        if (leer_entrada_directorio(
                disco, sb, i, &entrada) != 0) {
            return -2;
        }

        if (entrada.nombre[0] == '\0') {
            return i;
        }
    }

    return -1;
}


/* 5. Agregar un archivo al directorio */

int agregar_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre,
    uint32_t numero_inodo) {

    EntradaDirectorio entrada;
    Inodo inodo;

    /* Validar nombre */

    if (nombre == NULL ||
        nombre[0] == '\0' ||
        strlen(nombre) >= MAX_NOMBRE) {
        return -1;
    }

    /* No permitir rutas ni directorios especiales */

    if (strchr(nombre, '/') != NULL ||
        strcmp(nombre, ".") == 0 ||
        strcmp(nombre, "..") == 0) {
        return -1;
    }

    /* Validar numero de inodo */

    if (numero_inodo >= sb->total_inodos) {
        return -1;
    }

    /* Comprobar que el inodo esta reservado */

    if (bitmap_leer(
            disco,
            sb->inicio_bitmap_inodos,
            numero_inodo) != 1) {
        return -1;
    }

    if (leer_inodo(
            disco, sb,
            numero_inodo, &inodo) != 0 ||
        inodo.ocupado != 1) {
        return -1;
    }

    /* Comprobar que el nombre no existe */

    if (buscar_archivo(disco, sb, nombre) != -1) {
        return -1;
    }

    /* Evitar registrar dos nombres para un mismo inodo */

    for (uint32_t i = 0;
         i < TOTAL_ENTRADAS_DIRECTORIO; i++) {

        if (leer_entrada_directorio(
                disco, sb, i, &entrada) != 0) {
            return -1;
        }

        if (entrada.nombre[0] != '\0' &&
            entrada.numero_inodo == numero_inodo) {
            return -1;
        }
    }

    /* Buscar espacio disponible */

    int64_t indice = buscar_entrada_libre(disco, sb);

    if (indice < 0) {
        return -1;
    }

    /* Inicializar la entrada */

    memset(&entrada, 0, sizeof(EntradaDirectorio));

    memcpy(entrada.nombre, nombre, strlen(nombre) + 1);

    entrada.numero_inodo = numero_inodo;

    /* Guardar la entrada */

    return escribir_entrada_directorio(
        disco, sb, (uint32_t)indice, &entrada
    );
}


/* 6. Eliminar una entrada del directorio */

int eliminar_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre) {

    int64_t indice = buscar_archivo(disco, sb, nombre);

    if (indice < 0) {
        return -1;
    }

    EntradaDirectorio entrada;

    memset(&entrada, 0, sizeof(EntradaDirectorio));

    return escribir_entrada_directorio(
        disco, sb, (uint32_t)indice, &entrada
    );
}