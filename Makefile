.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Define DEVKITPRO (devkitPro) antes de compilar")
endif

include $(DEVKITARM)/3ds_rules

TARGET := dibujo
APP_TITLE := Dibujo
APP_DESCRIPTION := Dibujo con trazo ajustable
APP_AUTHOR := Enzo

SRC := $(wildcard source/*.c)
OBJ := $(patsubst source/%.c,build/%.o,$(SRC))

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) -D__3DS__
LDFLAGS := -specs=3dsx.specs -g $(ARCH)

LIBDIRS := $(PORTLIBS) $(CTRULIB)
INCLUDE := $(foreach dir,$(LIBDIRS),-I$(dir)/include)
LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
LIBS := -lcitro2d -lcitro3d -lctru -lm

all: $(TARGET).3dsx

build/%.o: source/%.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDE) -c $< -o $@

$(TARGET).elf: $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) $(LIBPATHS) $(LIBS) -o $@

$(TARGET).smdh:
	smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" icon.png $@

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	3dsxtool $< $@ --smdh=$(TARGET).smdh

clean:
	rm -rf build $(TARGET).elf $(TARGET).3dsx $(TARGET).smdh

.PHONY: all clean
