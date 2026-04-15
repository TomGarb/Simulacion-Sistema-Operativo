# Orden: utils primero (librería estática usada por los demás módulos).
MODULES = utils cpu io kernel_memory kernel_scheduler memory_stick swap
CI_BUILD_MODULES = utils cpu io kernel_memory kernel_scheduler memory_stick swap
CI_TEST_MODULES = utils kernel_scheduler
CI_SMOKE_BINS = cpu io kernel_memory kernel_scheduler memory_stick swap

MAKE ?= make --no-print-directory

.PHONY: all clean ci-build ci-unit ci-smoke ci-check
all:
	@for d in $(MODULES); do $(MAKE) -C $$d || exit 1; done

clean:
	@for d in $(MODULES); do $(MAKE) -C $$d clean; done

ci-build: clean
	@for d in $(CI_BUILD_MODULES); do $(MAKE) -C $$d || exit 1; done

ci-unit:
	@for d in $(CI_TEST_MODULES); do $(MAKE) -C $$d test || exit 1; done

ci-smoke: ci-build
	@bash scripts/ci/smoke.sh $(CI_SMOKE_BINS)

ci-check: ci-unit ci-smoke
