# Sistema de Archivos Virtual - ESCOM

# Compilador
CC = gcc

# Opciones de compilacion
CFLAGS = -std=c11 -Wall -Wextra -pedantic

# Nombre del ejecutable
TARGET = vfs

# Archivos fuente
SRC = main.c disco.c bitmap.c inodo.c directorio.c operaciones.c

# Archivos objeto
OBJ = $(SRC:.c=.o)

# Regla principal
all: $(TARGET)

# Generar ejecutable
$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $(TARGET)

# Compilar archivos fuente
%.o: %.c vfs.h
	$(CC) $(CFLAGS) -c $< -o $@

# Eliminar archivos generados
clean:
	rm -f $(OBJ) $(TARGET)

# Reglas que no representan archivos
.PHONY: all clean