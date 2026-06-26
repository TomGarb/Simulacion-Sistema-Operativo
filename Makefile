# Orden: utils primero (librería estática usada por los demás módulos).
MODULES = utils cpu io kernel_memory kernel_scheduler memory_stick swap
CI_BUILD_MODULES = $(MODULES)
CI_UNIT_MODULES = $(MODULES)
CI_SMOKE_TARGETS = $(MODULES)

MAKE ?= make --no-print-directory

.PHONY: all clean ci-build ci-unit ci-smoke ci-integration ci-cp2 ci-cp3 ci-static ci-plug-n-pray ci-advisory ci-check ci-quick ci-full ci-all
all:
	@for d in $(MODULES); do $(MAKE) -C $$d || exit 1; done

clean:
	@for d in $(MODULES); do $(MAKE) -C $$d clean; done

ci-build: clean
	@printf '\n==> CI build\n'
	@for d in $(CI_BUILD_MODULES); do $(MAKE) -C $$d || exit 1; done

ci-unit:
	@printf '\n==> CI unit\n'
	@for d in $(CI_UNIT_MODULES); do $(MAKE) -C $$d test-ci || exit 1; done

ci-smoke: ci-build
	@printf '\n==> CI smoke\n'
	@bash scripts/ci/smoke.sh $(CI_SMOKE_TARGETS)

ci-integration: ci-build
	@printf '\n==> CI integration (CP1)\n'
	@bash scripts/ci/integration-cp1.sh

ci-cp2: ci-build
	@printf '\n==> CI integration (CP2 advisory)\n'
	@bash scripts/ci/integration-cp2.sh

ci-cp3: ci-build
	@printf '\n==> CI integration (CP3 advisory)\n'
	@bash scripts/ci/integration-cp3.sh

ci-static:
	@printf '\n==> CI static analysis (advisory)\n'
	@bash scripts/ci/static-analysis.sh

ci-plug-n-pray:
	@printf '\n==> CI Plug-n-Pray\n'
	@bash scripts/ci/plug-n-pray.sh

ci-advisory: ci-static ci-cp2 ci-cp3

ci-check: ci-unit ci-smoke ci-integration

ci-quick: ci-build ci-smoke

ci-full: ci-unit ci-smoke ci-integration ci-cp2 ci-cp3 ci-static ci-plug-n-pray

ci-all: ci-check
