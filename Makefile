# Orden: utils primero (librería estática usada por los demás módulos).
MODULES = utils cpu io kernel_memory kernel_scheduler memory_stick swap

MAKE ?= make --no-print-directory

.PHONY: all clean
all:
	@for d in $(MODULES); do $(MAKE) -C $$d || exit 1; done

clean:
	@for d in $(MODULES); do $(MAKE) -C $$d clean; done
