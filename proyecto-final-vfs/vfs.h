#ifndef VFS_H
#define VFS_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

/* Constantes del sistema */

#define FIRMA_MAGICA "VFS_INODE_ESCOM"
#define TAM_BLOQUE 1024
#define TOTAL_INODOS 128
#define NUM_DIRECTOS 10
#define MAX_NOMBRE 28
#define TOTAL_ENTRADAS_DIRECTORIO 128
#define APUNTADORES_POR_BLOQUE 256

#define MAX_BLOQUES_ARCHIVO \
    (NUM_DIRECTOS + APUNTADORES_POR_BLOQUE + \
    APUNTADORES_POR_BLOQUE * APUNTADORES_POR_BLOQUE)

/* Estructura del superbloque */

typedef struct {
    char firma[16];

    uint32_t tam_bloque;
    uint32_t total_bloques;
    uint32_t total_inodos;

    uint32_t inodos_libres;
    uint32_t bloques_libres;

    uint32_t inicio_bitmap_inodos;
    uint32_t inicio_bitmap_datos;
    uint32_t inicio_tabla_inodos;
    uint32_t inicio_directorio;
    uint32_t inicio_datos;

} Superbloque;

/* Estructura del nodo-i */

typedef struct {
    int64_t fecha_creacion;

    uint32_t tam_bytes;
    uint32_t bloques_datos;

    uint32_t directos[NUM_DIRECTOS];
    uint32_t indirecto_simple;
    uint32_t indirecto_doble;

    uint8_t ocupado;
    uint8_t reservado[7];

} Inodo;

/* Entrada del directorio raiz */

typedef struct {
    char nombre[MAX_NOMBRE];
    uint32_t numero_inodo;

} EntradaDirectorio;

/* Verificacion del tamano de las estructuras */

_Static_assert(sizeof(Inodo) == 72,
               "Tamano incorrecto del inodo");

_Static_assert(sizeof(EntradaDirectorio) == 32,
               "Tamano incorrecto de entrada");

_Static_assert(sizeof(Superbloque) <= TAM_BLOQUE,
               "El superbloque excede un bloque");


   /* Prototipos de funciones de disco.c */

int formatear_disco(const char *ruta, const char *tamano_mb);  



/* Prototipos de funciones de bitmap.c */

int bitmap_leer(FILE *disco, uint32_t inicio,
                uint32_t indice);

int bitmap_escribir(FILE *disco, uint32_t inicio,
                    uint32_t indice, int estado);

int64_t bitmap_buscar_libre(FILE *disco,
                          uint32_t inicio,
                          uint32_t cantidad);



                        
 /* Funciones de acceso al disco */

int leer_superbloque(FILE *disco, Superbloque *sb);

int escribir_superbloque(FILE *disco,
                         const Superbloque *sb);

int leer_bloque(FILE *disco,
                const Superbloque *sb,
                uint32_t numero_bloque,
                void *buffer);

int escribir_bloque(FILE *disco,
                    const Superbloque *sb,
                    uint32_t numero_bloque,
                    const void *buffer);  


         /* Asignacion y liberacion de recursos */

int64_t reservar_bloque(FILE *disco,
                        Superbloque *sb);

int liberar_bloque(FILE *disco,
                   Superbloque *sb,
                   uint32_t bloque);

int64_t reservar_inodo(FILE *disco,
                       Superbloque *sb);

int liberar_inodo(FILE *disco,
                  Superbloque *sb,
                  uint32_t numero_inodo);           
         
                  

/* Funciones de gestion de inodos */

int leer_inodo(FILE *disco,
               const Superbloque *sb,
               uint32_t numero_inodo,
               Inodo *inodo);

int escribir_inodo(FILE *disco,
                   const Superbloque *sb,
                   uint32_t numero_inodo,
                   const Inodo *inodo);

void inicializar_inodo(Inodo *inodo);

int limpiar_inodo(FILE *disco,
                  const Superbloque *sb,
                  uint32_t numero_inodo);

/* Funciones de direccionamiento */

int64_t obtener_bloque_archivo(
    FILE *disco,
    const Superbloque *sb,
    const Inodo *inodo,
    uint32_t bloque_logico
);

int64_t asignar_bloque_archivo(
    FILE *disco,
    Superbloque *sb,
    Inodo *inodo,
    uint32_t bloque_logico
);



#define LIMITE_INDIRECTO_SIMPLE (NUM_DIRECTOS + APUNTADORES_POR_BLOQUE)



#define LIMITE_INDIRECTO_DOBLE \
    (LIMITE_INDIRECTO_SIMPLE + \
    APUNTADORES_POR_BLOQUE * APUNTADORES_POR_BLOQUE)



    /* Liberacion de bloques de un archivo */

int liberar_bloques_archivo(
    FILE *disco,
    Superbloque *sb,
    Inodo *inodo
);




/* Funciones de gestion del directorio raiz */

int leer_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    uint32_t indice,
    EntradaDirectorio *entrada
);

int escribir_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    uint32_t indice,
    const EntradaDirectorio *entrada
);

int64_t buscar_archivo(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre
);

int64_t buscar_entrada_libre(
    FILE *disco,
    const Superbloque *sb
);

int agregar_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre,
    uint32_t numero_inodo
);

int eliminar_entrada_directorio(
    FILE *disco,
    const Superbloque *sb,
    const char *nombre
);





/* Operaciones sobre archivos */

int copiar_real_virtual(
    const char *ruta_disco,
    const char *ruta_origen,
    const char *nombre_destino
);


/* Copiar archivo virtual al sistema real */

int copiar_virtual_real(
    const char *ruta_disco,
    const char *nombre_origen,
    const char *ruta_destino
);





/* Eliminar archivo del disco virtual */

int borrar_archivo(
    const char *ruta_disco,
    const char *nombre_archivo
);



/* Listar archivos del disco virtual */

int listar_archivos(
    const char *ruta_disco
);



#endif