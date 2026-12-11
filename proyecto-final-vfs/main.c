#include "vfs.h"

/* Mostrar instrucciones de uso */

void mostrar_uso(void) {
    printf("Sistema de Archivos Virtual - ESCOM\n");
    printf("\nComandos disponibles:\n");

    printf("./vfs formatear <archivo_disco> <tamano_MB>\n");

    printf("./vfs copiar [rv|vr] <archivo_disco> "
           "<archivo_origen> <archivo_destino>\n");

    printf("./vfs borrar <archivo_disco> "
           "<nombre_archivo_virtual>\n");

    printf("./vfs listar <archivo_disco>\n");
}

/* Funcion principal */

int main(int argc, char *argv[]) {

    if (argc < 2) {
        mostrar_uso();
        return EXIT_FAILURE;
    }

    if (strcmp(argv[1], "formatear") == 0) {

        if (argc != 4) {
            mostrar_uso();
            return EXIT_FAILURE;
        }

       return formatear_disco(argv[2], argv[3]);

    } else if (strcmp(argv[1], "copiar") == 0) {

        if (argc != 6) {
            mostrar_uso();
            return EXIT_FAILURE;
        }

        if (strcmp(argv[2], "rv") != 0 &&
            strcmp(argv[2], "vr") != 0) {
            printf("Error: modo de copia invalido.\n");
            return EXIT_FAILURE;
        }

       if (strcmp(argv[2], "rv") == 0) {

    return copiar_real_virtual(
        argv[3],
        argv[4],
        argv[5]
    ) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;

} else {

    return copiar_virtual_real(
        argv[3],
        argv[4],
        argv[5]
    ) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

    } else if (strcmp(argv[1], "borrar") == 0) {

        if (argc != 4) {
            mostrar_uso();
            return EXIT_FAILURE;
        }

        return borrar_archivo(
    argv[2],
    argv[3]
) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;

    } else if (strcmp(argv[1], "listar") == 0) {

        if (argc != 3) {
            mostrar_uso();
            return EXIT_FAILURE;
        }

       return listar_archivos(
    argv[2]
) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;

    } else {

        printf("Error: comando desconocido.\n");
        mostrar_uso();
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}