.PHONY: help clean clean-preview
.DEFAULT_GOAL := help

PYTHON ?= python3

help:
	@echo 'make clean-preview  List generated files and build directories to remove'
	@echo 'make clean          Remove generated outputs (preserves source and model assets)'
	@echo 'Build applications using the CMake presets documented in README.md.'

clean-preview:
	$(PYTHON) scripts/clean.py --dry-run

clean:
	$(PYTHON) scripts/clean.py
