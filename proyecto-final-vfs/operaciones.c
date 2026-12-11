#include "vfs.h"
/* Calcular bloques de datos e indices necesarios */
static uint32_t calcular_bloques_necesarios(
    uint32_t datos) {
    uint32_t total = datos;
    /* Indirecto simple */
    if (datos > NUM_DIRECTOS) {
        total++;
    }
    /* Indirecto doble */
    if (datos > LIMITE_INDIRECTO_SIMPLE) {
        uint32_t restantes =
            datos - LIMITE_INDIRECTO_SIMPLE;
        /* Indices de primer nivel */
        total++;
        /* Indices de segundo nivel */
        total += restantes / APUNTADORES_POR_BLOQUE;
        if (restantes % APUNTADORES_POR_BLOQUE != 0) {
            total++;
        }
    }
    return total;
}
/* Copiar un archivo real al disco virtual */
int copiar_real_virtual(
    const char *ruta_disco,
    const char *ruta_origen,
    const char *nombre_destino) {
    FILE *origen = NULL;
    FILE *disco = NULL;
    Superbloque sb;
    Inodo inodo;
    int64_t numero_inodo = -1;
    unsigned char buffer[TAM_BLOQUE];
    int resultado = -1;
    uint32_t bytes_copiados = 0;
    uint32_t bloque_logico = 0;
    /* 1. Validar nombre de destino */
    if (nombre_destino == NULL ||
        nombre_destino[0] == '\0' ||
        strlen(nombre_destino) >= MAX_NOMBRE ||
        strchr(nombre_destino, '/') != NULL ||
        strcmp(nombre_destino, ".") == 0 ||
        strcmp(nombre_destino, "..") == 0) {
        fprintf(stderr, "Error: nombre invalido.\n");
        return -1;
    }
    /* 2. Abrir archivo real */
    origen = fopen(ruta_origen, "rb");
    if (origen == NULL) {
        perror("Error al abrir archivo de origen");
        goto finalizar;
    }
    /* 3. Obtener tamano del archivo */
    if (fseek(origen, 0, SEEK_END) != 0) {
        perror("Error al determinar tamano");
        goto finalizar;
    }
    long tamano = ftell(origen);
    if (tamano < 0) {
        perror("Error al obtener tamano");
        goto finalizar;
    }
    uint64_t capacidad_maxima =
        (uint64_t)MAX_BLOQUES_ARCHIVO * TAM_BLOQUE;
    if ((uint64_t)tamano > capacidad_maxima) {
        fprintf(stderr, "Error: archivo demasiado grande.\n");
        goto finalizar;
    }
    if (fseek(origen, 0, SEEK_SET) != 0) {
        perror("Error al regresar al inicio");
        goto finalizar;
    }
    uint32_t tam_bytes = (uint32_t)tamano;
    /* 4. Calcular bloques necesarios */
    uint32_t bloques_datos =
        tam_bytes / TAM_BLOQUE +
        (tam_bytes % TAM_BLOQUE != 0);
    uint32_t bloques_necesarios =
        calcular_bloques_necesarios(bloques_datos);
    /* 5. Abrir disco virtual */
    disco = fopen(ruta_disco, "rb+");
    if (disco == NULL) {
        perror("Error al abrir disco virtual");
        goto finalizar;
    }
    /* 6. Leer superbloque */
    if (leer_superbloque(disco, &sb) != 0) {
        fprintf(stderr, "Error al leer superbloque.\n");
        goto finalizar;
    }
    /* 7. Validar recursos disponibles */
    if (sb.inodos_libres == 0) {
        fprintf(stderr, "Error: no hay inodos libres.\n");
        goto finalizar;
    }
    if (sb.bloques_libres < bloques_necesarios) {
        fprintf(stderr, "Error: espacio insuficiente.\n");
        goto finalizar;
    }
    /* 8. Comprobar que el nombre no existe */
    int64_t busqueda =
        buscar_archivo(disco, &sb, nombre_destino);
    if (busqueda >= 0) {
        fprintf(stderr, "Error: el archivo ya existe.\n");
        goto finalizar;
    }
    if (busqueda == -2) {
        fprintf(stderr, "Error al consultar directorio.\n");
        goto finalizar;
    }
    if (buscar_entrada_libre(disco, &sb) < 0) {
        fprintf(stderr, "Error: directorio no disponible.\n");
        goto finalizar;
    }
    /* 9. Reservar e inicializar inodo */
    numero_inodo = reservar_inodo(disco, &sb);
    if (numero_inodo < 0) {
        fprintf(stderr, "Error al reservar inodo.\n");
        goto finalizar;
    }
    inicializar_inodo(&inodo);
    /* 10. Copiar contenido por bloques */
    while (bytes_copiados < tam_bytes) {
        memset(buffer, 0, TAM_BLOQUE);
        uint32_t restantes =
            tam_bytes - bytes_copiados;
        size_t cantidad =
            restantes < TAM_BLOQUE
            ? restantes
            : TAM_BLOQUE;
        size_t leidos = fread(
            buffer, 1, cantidad, origen
        );
        if (leidos != cantidad) {
            fprintf(stderr, "Error al leer archivo real.\n");
            goto recuperar;
        }
        int64_t bloque_fisico =
            asignar_bloque_archivo(
                disco,
                &sb,
                &inodo,
                bloque_logico
            );
        if (bloque_fisico < 0) {
            fprintf(stderr, "Error al asignar bloque.\n");
            goto recuperar;
        }
        if (escribir_bloque(
                disco,
                &sb,
                (uint32_t)bloque_fisico,
                buffer) != 0) {
            fprintf(stderr, "Error al escribir bloque.\n");
            goto recuperar;
        }
        bytes_copiados += (uint32_t)leidos;
        bloque_logico++;
    }
    /* 11. Actualizar y guardar inodo */
    inodo.tam_bytes = bytes_copiados;
    if (escribir_inodo(
            disco,
            &sb,
            (uint32_t)numero_inodo,
            &inodo) != 0) {
        fprintf(stderr, "Error al guardar inodo.\n");
        goto recuperar;
    }
    /* 12. Registrar archivo en directorio */
    if (agregar_entrada_directorio(
            disco,
            &sb,
            nombre_destino,
            (uint32_t)numero_inodo) != 0) {
        fprintf(stderr, "Error al registrar archivo.\n");
        /* No liberar recursos si el registro pudo
           haberse escrito parcialmente. */
        fprintf(stderr,
                "Advertencia: revisar consistencia del disco.\n");
        goto finalizar;
    }
    resultado = 0;
    goto finalizar;
recuperar:
    /* Recuperar recursos ante errores de copia */
    if (liberar_bloques_archivo(
            disco, &sb, &inodo) != 0) {
        fprintf(stderr, "Error al recuperar bloques.\n");
        goto finalizar;
    }
    if (limpiar_inodo(
            disco,
            &sb,
            (uint32_t)numero_inodo) != 0) {
        fprintf(stderr, "Error al limpiar inodo.\n");
        goto finalizar;
    }
    if (liberar_inodo(
            disco,
            &sb,
            (uint32_t)numero_inodo) != 0) {
        fprintf(stderr, "Error al recuperar inodo.\n");
    }
finalizar:
    if (origen != NULL) {
        if (fclose(origen) != 0) {
            resultado = -1;
        }
    }
    if (disco != NULL) {
        if (fclose(disco) != 0) {
            resultado = -1;
        }
    }
    if (resultado == 0) {
        printf("\nArchivo copiado correctamente.\n");
        printf("Nombre virtual: %s\n", nombre_destino);
        printf("Bytes copiados: %u\n", bytes_copiados);
        printf("Bloques de datos: %u\n", bloque_logico);
        printf("Numero de inodo: %lld\n",
               (long long)numero_inodo);
    }
    return resultado;
}
/* Copiar un archivo virtual al sistema real */
int copiar_virtual_real(
    const char *ruta_disco,
    const char *nombre_origen,
    const char *ruta_destino) {
    FILE *disco = NULL;
    FILE *destino = NULL;
    Superbloque sb;
    EntradaDirectorio entrada;
    Inodo inodo;
    unsigned char buffer[TAM_BLOQUE];
    uint32_t bytes_copiados = 0;
    uint32_t bloque_logico = 0;
    int resultado = -1;
    int destino_creado = 0;
    /* 1. Abrir disco virtual */
    disco = fopen(ruta_disco, "rb");
    if (disco == NULL) {
        perror("Error al abrir disco virtual");
        goto finalizar;
    }
    /* 2. Leer superbloque */
    if (leer_superbloque(disco, &sb) != 0) {
        fprintf(stderr, "Error al leer superbloque.\n");
        goto finalizar;
    }
    /* 3. Buscar archivo en directorio */
    int64_t indice = buscar_archivo(
        disco, &sb, nombre_origen
    );
    if (indice == -1) {
        fprintf(stderr, "Error: el archivo no existe.\n");
        goto finalizar;
    }
    if (indice < 0) {
        fprintf(stderr, "Error al consultar directorio.\n");
        goto finalizar;
    }
    /* 4. Leer entrada del directorio */
    if (leer_entrada_directorio(
            disco,
            &sb,
            (uint32_t)indice,
            &entrada) != 0) {
        fprintf(stderr, "Error al leer entrada.\n");
        goto finalizar;
    }
    /* 5. Validar numero de inodo */
    if (entrada.numero_inodo >= sb.total_inodos) {
        fprintf(stderr, "Error: inodo invalido.\n");
        goto finalizar;
    }
    /* 6. Verificar bitmap de inodos */
    if (bitmap_leer(
            disco,
            sb.inicio_bitmap_inodos,
            entrada.numero_inodo) != 1) {
        fprintf(stderr, "Error: inodo no reservado.\n");
        goto finalizar;
    }
    /* 7. Leer inodo */
    if (leer_inodo(
            disco,
            &sb,
            entrada.numero_inodo,
            &inodo) != 0) {
        fprintf(stderr, "Error al leer inodo.\n");
        goto finalizar;
    }
    if (inodo.ocupado != 1) {
        fprintf(stderr, "Error: inodo desocupado.\n");
        goto finalizar;
    }
    /* 8. Validar metadatos */
    uint32_t bloques_esperados =
        inodo.tam_bytes / TAM_BLOQUE +
        (inodo.tam_bytes % TAM_BLOQUE != 0);
    if (bloques_esperados > MAX_BLOQUES_ARCHIVO ||
        bloques_esperados != inodo.bloques_datos) {
        fprintf(stderr, "Error: metadatos inconsistentes.\n");
        goto finalizar;
    }
    /* 9. Crear archivo real sin sobrescribir */
    destino = fopen(ruta_destino, "wbx");
    if (destino == NULL) {
        perror("Error al crear archivo de destino");
        goto finalizar;
    }
    destino_creado = 1;
    /* 10. Recuperar contenido por bloques */
    while (bytes_copiados < inodo.tam_bytes) {
        int64_t bloque_fisico =
            obtener_bloque_archivo(
                disco,
                &sb,
                &inodo,
                bloque_logico
            );
        if (bloque_fisico < 0) {
            fprintf(stderr, "Error al localizar bloque.\n");
            goto finalizar;
        }
        if (leer_bloque(
                disco,
                &sb,
                (uint32_t)bloque_fisico,
                buffer) != 0) {
            fprintf(stderr, "Error al leer bloque.\n");
            goto finalizar;
        }
        /* Calcular bytes que debemos recuperar */
        uint32_t restantes =
            inodo.tam_bytes - bytes_copiados;
        size_t cantidad =
            restantes < TAM_BLOQUE
            ? restantes
            : TAM_BLOQUE;
        /* Escribir solamente los bytes originales */
        if (fwrite(
                buffer,
                1,
                cantidad,
                destino) != cantidad) {
            fprintf(stderr, "Error al escribir archivo.\n");
            goto finalizar;
        }
        bytes_copiados += (uint32_t)cantidad;
        bloque_logico++;
    }
    resultado = 0;
finalizar:
    /* Cerrar archivo real */
    if (destino != NULL) {
        if (fclose(destino) != 0) {
            perror("Error al cerrar archivo de destino");
            resultado = -1;
        }
    }
    /* Cerrar disco virtual */
    if (disco != NULL) {
        if (fclose(disco) != 0) {
            resultado = -1;
        }
    }
    /* Eliminar archivo incompleto si hubo un error */
    if (resultado != 0 && destino_creado == 1) {
        if (remove(ruta_destino) != 0) {
            perror("Error al eliminar archivo incompleto");
        }
    }
    /* Mostrar resultado */
    if (resultado == 0) {
        printf("\nArchivo recuperado correctamente.\n");
        printf("Nombre virtual: %s\n", nombre_origen);
        printf("Archivo real: %s\n", ruta_destino);
        printf("Bytes recuperados: %u\n", bytes_copiados);
        printf("Bloques de datos: %u\n", bloque_logico);
        printf("Numero de inodo: %u\n",
               entrada.numero_inodo);
    }
    return resultado;
}
/* Eliminar un archivo del disco virtual */
int borrar_archivo(
    const char *ruta_disco,
    const char *nombre_archivo) {
    FILE *disco = NULL;
    Superbloque sb;
    EntradaDirectorio entrada;
    Inodo inodo;
    int resultado = -1;
    uint32_t bloques_antes = 0;
    uint32_t inodos_antes = 0;
    uint32_t bytes_eliminados = 0;
    /* 1. Abrir disco virtual */
    disco = fopen(ruta_disco, "rb+");
    if (disco == NULL) {
        perror("Error al abrir disco virtual");
        goto finalizar;
    }
    /* 2. Leer superbloque */
    if (leer_superbloque(disco, &sb) != 0) {
        fprintf(stderr, "Error al leer superbloque.\n");
        goto finalizar;
    }
    /* Guardar estado inicial */
    bloques_antes = sb.bloques_libres;
    inodos_antes = sb.inodos_libres;
    /* 3. Buscar archivo */
    int64_t indice = buscar_archivo(
        disco, &sb, nombre_archivo
    );
    if (indice == -1) {
        fprintf(stderr, "Error: el archivo no existe.\n");
        goto finalizar;
    }
    if (indice < 0) {
        fprintf(stderr, "Error al consultar directorio.\n");
        goto finalizar;
    }
    /* 4. Leer entrada del directorio */
    if (leer_entrada_directorio(
            disco,
            &sb,
            (uint32_t)indice,
            &entrada) != 0) {
        fprintf(stderr, "Error al leer entrada.\n");
        goto finalizar;
    }
    /* 5. Validar numero de inodo */
    if (entrada.numero_inodo >= sb.total_inodos) {
        fprintf(stderr, "Error: inodo invalido.\n");
        goto finalizar;
    }
    /* 6. Verificar bitmap de inodos */
    if (bitmap_leer(
            disco,
            sb.inicio_bitmap_inodos,
            entrada.numero_inodo) != 1) {
        fprintf(stderr, "Error: inodo no reservado.\n");
        goto finalizar;
    }
    /* 7. Leer inodo */
    if (leer_inodo(
            disco,
            &sb,
            entrada.numero_inodo,
            &inodo) != 0) {
        fprintf(stderr, "Error al leer inodo.\n");
        goto finalizar;
    }
    if (inodo.ocupado != 1) {
        fprintf(stderr, "Error: inodo desocupado.\n");
        goto finalizar;
    }
    /* 8. Validar metadatos */
    uint32_t bloques_esperados =
        inodo.tam_bytes / TAM_BLOQUE +
        (inodo.tam_bytes % TAM_BLOQUE != 0);
    if (bloques_esperados > MAX_BLOQUES_ARCHIVO ||
        bloques_esperados != inodo.bloques_datos) {
        fprintf(stderr, "Error: metadatos inconsistentes.\n");
        goto finalizar;
    }
    bytes_eliminados = inodo.tam_bytes;
    /* 9. Eliminar entrada del directorio */
    if (eliminar_entrada_directorio(
            disco,
            &sb,
            nombre_archivo) != 0) {
        fprintf(stderr, "Error al eliminar entrada.\n");
        goto finalizar;
    }
    /* 10. Liberar bloques de datos e indices */
    if (liberar_bloques_archivo(
            disco,
            &sb,
            &inodo) != 0) {
        fprintf(stderr, "Error al liberar bloques.\n");
        goto error_consistencia;
    }
    /* 11. Limpiar estructura del inodo */
    if (limpiar_inodo(
            disco,
            &sb,
            entrada.numero_inodo) != 0) {
        fprintf(stderr, "Error al limpiar inodo.\n");
        goto error_consistencia;
    }
    /* 12. Liberar inodo en bitmap */
    if (liberar_inodo(
            disco,
            &sb,
            entrada.numero_inodo) != 0) {
        fprintf(stderr, "Error al liberar inodo.\n");
        goto error_consistencia;
    }
    resultado = 0;
    goto finalizar;
error_consistencia:
    fprintf(stderr,
            "Advertencia: eliminacion incompleta.\n");
    fprintf(stderr,
            "Es necesario revisar la consistencia del disco.\n");
finalizar:
    if (disco != NULL) {
        if (fclose(disco) != 0) {
            perror("Error al cerrar disco virtual");
            resultado = -1;
        }
    }
    if (resultado == 0) {
        printf("\nArchivo eliminado correctamente.\n");
        printf("Nombre virtual: %s\n", nombre_archivo);
        printf("Bytes eliminados: %u\n",
               bytes_eliminados);
        printf("Numero de inodo liberado: %u\n",
               entrada.numero_inodo);
        printf("Bloques recuperados: %u\n",
               sb.bloques_libres - bloques_antes);
        printf("Inodos recuperados: %u\n",
               sb.inodos_libres - inodos_antes);
        printf("Bloques libres actuales: %u\n",
               sb.bloques_libres);
        printf("Inodos libres actuales: %u\n",
               sb.inodos_libres);
    }
    return resultado;
}

/* Listar archivos almacenados en el disco virtual */
int listar_archivos(const char *ruta_disco) {
    FILE *disco = NULL;
    Superbloque sb;
    EntradaDirectorio entrada;
    Inodo inodo;
    uint32_t archivos = 0;
    uint64_t bytes_totales = 0;
    int resultado = -1;
    /* 1. Abrir disco virtual */
    disco = fopen(ruta_disco, "rb");
    if (disco == NULL) {
        perror("Error al abrir disco virtual");
        return -1;
    }
    /* 2. Leer superbloque */
    if (leer_superbloque(disco, &sb) != 0) {
        fprintf(stderr, "Error al leer superbloque.\n");
        goto finalizar;
    }
    /* 3. Mostrar encabezado */
    printf("\n");
    printf("=============================================================="
           "==================================================\n");
    printf("              SISTEMA DE ARCHIVOS VIRTUAL - ESCOM\n");
    printf("=============================================================="
           "==================================================\n");
    printf("Disco virtual: %s\n\n", ruta_disco);
    printf("%-28s %6s %14s %16s %18s %-19s\n",
           "Nombre",
           "Nodo-i",
           "Tamano (bytes)",
           "Bloques de datos",
           "Bloques de indices",
           "Fecha de creacion");
    printf("--------------------------------------------------------------"
           "--------------------------------------------------\n");
    /* 4. Recorrer directorio raiz */
    for (uint32_t i = 0; i < sb.total_inodos; i++) {
        if (leer_entrada_directorio(
                disco,
                &sb,
                i,
                &entrada) != 0) {
            fprintf(stderr,
                    "Error al leer entrada del directorio.\n");
            goto finalizar;
        }
        /* Ignorar entradas vacias */
        if (entrada.nombre[0] == '\0') {
            continue;
        }
        /* 5. Validar numero de inodo */
        if (entrada.numero_inodo >= sb.total_inodos) {
            fprintf(stderr, "Error: inodo invalido.\n");
            goto finalizar;
        }
        /* 6. Verificar bitmap de inodos */
        if (bitmap_leer(
                disco,
                sb.inicio_bitmap_inodos,
                entrada.numero_inodo) != 1) {
            fprintf(stderr, "Error: inodo no reservado.\n");
            goto finalizar;
        }
        /* 7. Leer inodo asociado */
        if (leer_inodo(
                disco,
                &sb,
                entrada.numero_inodo,
                &inodo) != 0) {
            fprintf(stderr, "Error al leer inodo.\n");
            goto finalizar;
        }
        if (inodo.ocupado != 1) {
            fprintf(stderr, "Error: inodo desocupado.\n");
            goto finalizar;
        }
        /* 8. Convertir fecha de creacion */
        char fecha[32] = "No disponible";
        time_t tiempo = (time_t)inodo.fecha_creacion;
        struct tm *informacion = localtime(&tiempo);
        if (informacion != NULL) {
            if (strftime(
                    fecha,
                    sizeof(fecha),
                    "%Y-%m-%d %H:%M:%S",
                    informacion) == 0) {
                strcpy(fecha, "No disponible");
            }
        }
        /* 9. Mostrar informacion del archivo */
        uint32_t bloques_indices =
            calcular_bloques_necesarios(inodo.bloques_datos) -
            inodo.bloques_datos;

        printf("%-28s %6u %14u %16u %18u %-19s\n",
               entrada.nombre,
               entrada.numero_inodo,
               inodo.tam_bytes,
               inodo.bloques_datos,
               bloques_indices,
               fecha);
        archivos++;
        bytes_totales += inodo.tam_bytes;
    }
    /* 10. Directorio vacio */
    if (archivos == 0) {
        printf("No hay archivos almacenados.\n");
    }
    /* 11. Mostrar resumen */
    printf("--------------------------------------------------------------"
           "--------------------------------------------------\n");
    printf("Archivos almacenados: %u\n", archivos);
    printf("Bytes almacenados:    %llu\n",
           (unsigned long long)bytes_totales);
    printf("Bloques totales:      %u\n", sb.total_bloques);
    printf("Bloques libres:       %u\n", sb.bloques_libres);
    printf("Inodos totales:       %u\n", sb.total_inodos);
    printf("Inodos libres:        %u\n", sb.inodos_libres);
    printf("Espacio libre:        %llu bytes\n",
           (unsigned long long)sb.bloques_libres *
           sb.tam_bloque);
    printf("Espacio libre:        %.2f KB\n",
           (double)sb.bloques_libres * sb.tam_bloque / 1024.0);
    printf("=============================================================="
           "==================================================\n");
    resultado = 0;
finalizar:
    if (fclose(disco) != 0) {
        perror("Error al cerrar disco virtual");
        resultado = -1;
    }
    return resultado;
}