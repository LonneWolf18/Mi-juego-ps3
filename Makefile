PS3DEV   ?= /usr/local/ps3dev
PSL1GHT  ?= $(PS3DEV)/psl1ght
PPU_CC   := powerpc64-ps3-elf-gcc
PPU_LD   := powerpc64-ps3-elf-gcc
PKGDIR   ?= /ruta/a/tu_pkg/USRDIR

TARGET   := oot_ps3_host
SRC      := $(wildcard src/*.c)      # <- recoge save_ps3.c automáticamente
OBJ      := $(SRC:.c=.o)

# -O3 -ffast-math + mcpu=cell -> PPU exprimido, cero stalls en el loop
CFLAGS   := -O3 -ffast-math -mcpu=cell -mhard-float -fno-semantic-interposition \
            -Wall -Wextra -Iinclude -I$(PSL1GHT)/ppu/include \
            -DPS3_HOST -D_GNU_SOURCE
LDFLAGS  := -L$(PSL1GHT)/ppu/lib \
            -lgcm -lpad -laudio -lfw -lfs -lsysutil -lppu -lpsl1ght -lm

all: EBOOT.BIN

%.o: %.c
	$(PPU_CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJ)
	$(PPU_LD) $(OBJ) $(LDFLAGS) -o $@

EBOOT.BIN: $(TARGET).elf
	$(PSL1GHT)/host/bin/make_self $< $@
	@echo "==> EBOOT.BIN listo."

install: EBOOT.BIN
	cp EBOOT.BIN $(PKGDIR)/
	@echo "==> Copiado a $(PKGDIR). No reempaquetas el SAVEDATA, se crea solo."

clean:
	rm -f $(OBJ) $(TARGET).elf EBOOT.BIN

.PHONY: all clean install