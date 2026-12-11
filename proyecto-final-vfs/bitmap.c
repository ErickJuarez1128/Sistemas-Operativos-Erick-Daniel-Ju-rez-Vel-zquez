#include "vfs.h"
#include <limits.h>

/* Calcular la posicion de un byte del bitmap */

static int posicionar_bitmap(FILE *disco,
                             uint32_t inicio,
                             uint32_t indice) {

    uint64_t posicion =
        (uint64_t)inicio * TAM_BLOQUE + indice / 8;

    if (posicion > LONG_MAX) {
        return -1;
    }

    return fseek(disco, (long)posicion, SEEK_SET);
}

/* Consultar el estado de un bit */

int bitmap_leer(FILE *disco, uint32_t inicio,
                uint32_t indice) {

    uint8_t byte;
    uint32_t bit = indice % 8;

    if (posicionar_bitmap(disco, inicio, indice) != 0) {
        return -1;
    }

    if (fread(&byte, 1, 1, disco) != 1) {
        return -1;
    }

    return (byte >> bit) & 1;
}

/* Modificar el estado de un bit */

int bitmap_escribir(FILE *disco, uint32_t inicio,
                    uint32_t indice, int estado) {

    uint8_t byte;
    uint32_t bit = indice % 8;

    if (estado != 0 && estado != 1) {
        return -1;
    }

    if (posicionar_bitmap(disco, inicio, indice) != 0) {
        return -1;
    }

    if (fread(&byte, 1, 1, disco) != 1) {
        return -1;
    }

    if (estado == 1) {
        byte |= (1u << bit);
    } else {
        byte &= ~(1u << bit);
    }

    if (posicionar_bitmap(disco, inicio, indice) != 0) {
        return -1;
    }

    if (fwrite(&byte, 1, 1, disco) != 1) {
        return -1;
    }

    return 0;
}

/* Buscar el primer recurso libre */

int64_t bitmap_buscar_libre(FILE *disco,
                          uint32_t inicio,
                          uint32_t cantidad) {

    for (uint32_t i = 0; i < cantidad; i++) {

        int estado = bitmap_leer(disco, inicio, i);

        if (estado == -1) {
            return -2;
        }

        if (estado == 0) {
            return i;
        }
    }

    return -1;
}



/* Reservar un bloque del area de datos */

int64_t reservar_bloque(FILE *disco,
                        Superbloque *sb) {

    if (sb->bloques_libres == 0) {
        return -1;
    }

    uint32_t cantidad =
        sb->total_bloques - sb->inicio_datos;

    int64_t indice = bitmap_buscar_libre(
        disco,
        sb->inicio_bitmap_datos,
        cantidad
    );

    if (indice < 0) {
        return -1;
    }

    uint32_t bloque =
        sb->inicio_datos + (uint32_t)indice;

    unsigned char ceros[TAM_BLOQUE] = {0};

    if (escribir_bloque(disco, sb, bloque, ceros) != 0) {
        return -1;
    }

    if (bitmap_escribir(disco,
                        sb->inicio_bitmap_datos,
                        (uint32_t)indice, 1) != 0) {
        return -1;
    }

    sb->bloques_libres--;

    if (escribir_superbloque(disco, sb) != 0) {

        sb->bloques_libres++;

        bitmap_escribir(disco,
                        sb->inicio_bitmap_datos,
                        (uint32_t)indice, 0);

        return -1;
    }

    return bloque;
}

/* Liberar un bloque del area de datos */

int liberar_bloque(FILE *disco,
                   Superbloque *sb,
                   uint32_t bloque) {

    if (bloque < sb->inicio_datos ||
        bloque >= sb->total_bloques) {
        return -1;
    }

    uint32_t indice = bloque - sb->inicio_datos;

    if (bitmap_leer(disco,
                    sb->inicio_bitmap_datos,
                    indice) != 1) {
        return -1;
    }

    if (bitmap_escribir(disco,
                        sb->inicio_bitmap_datos,
                        indice, 0) != 0) {
        return -1;
    }

    sb->bloques_libres++;

    if (escribir_superbloque(disco, sb) != 0) {

        sb->bloques_libres--;

        bitmap_escribir(disco,
                        sb->inicio_bitmap_datos,
                        indice, 1);

        return -1;
    }

    return 0;
}

/* Reservar un nodo-i */

int64_t reservar_inodo(FILE *disco,
                       Superbloque *sb) {

    if (sb->inodos_libres == 0) {
        return -1;
    }

    int64_t indice = bitmap_buscar_libre(
        disco,
        sb->inicio_bitmap_inodos,
        sb->total_inodos
    );

    if (indice < 0) {
        return -1;
    }

    if (bitmap_escribir(disco,
                        sb->inicio_bitmap_inodos,
                        (uint32_t)indice, 1) != 0) {
        return -1;
    }

    sb->inodos_libres--;

    if (escribir_superbloque(disco, sb) != 0) {

        sb->inodos_libres++;

        bitmap_escribir(disco,
                        sb->inicio_bitmap_inodos,
                        (uint32_t)indice, 0);

        return -1;
    }

    return indice;
}

/* Liberar un nodo-i */

int liberar_inodo(FILE *disco,
                  Superbloque *sb,
                  uint32_t numero_inodo) {

    if (numero_inodo >= sb->total_inodos) {
        return -1;
    }

    if (bitmap_leer(disco,
                    sb->inicio_bitmap_inodos,
                    numero_inodo) != 1) {
        return -1;
    }

    if (bitmap_escribir(disco,
                        sb->inicio_bitmap_inodos,
                        numero_inodo, 0) != 0) {
        return -1;
    }

    sb->inodos_libres++;

    if (escribir_superbloque(disco, sb) != 0) {

        sb->inodos_libres--;

        bitmap_escribir(disco,
                        sb->inicio_bitmap_inodos,
                        numero_inodo, 1);

        return -1;
    }

    return 0;
}