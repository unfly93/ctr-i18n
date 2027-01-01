# ctr-i18n Makefile integration snippet
#
# Usage in your Nintendo 3DS project Makefile:
#
#   CTR_I18N_DIR        := path/to/ctr-i18n
#   CTR_I18N_ENABLE_3DS ?= 1
#   CTR_I18N_ENABLE_C2D ?= 0
#   include $(CTR_I18N_DIR)/ctr_i18n.mk
#
# Exposed variables:
#   CTR_I18N_INCLUDES   -> Include flags (-I...)
#   CTR_I18N_SRCS       -> Selected C source files (core + optional 3ds / c2d)
#   CTR_I18N_GEN        -> Path to tools/gen_i18n.py
#
# Optional helper macro to add a codegen rule (place AFTER your default 'all:' target,
# and pass space-separated langs, e.g. "en zh-CN ja"):
#   $(eval $(call ctr_i18n_codegen,locales,build/app_i18n_ids.h,build/app_i18n_data.c,APP_STR_,en zh-CN ja,g_app_i18n_table))

CTR_I18N_DIR        ?= $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
CTR_I18N_ENABLE_3DS ?= 1
CTR_I18N_ENABLE_C2D ?= 0
CTR_I18N_PYTHON     ?= python3

CTR_I18N_EMPTY      :=
CTR_I18N_SPACE      := $(CTR_I18N_EMPTY) $(CTR_I18N_EMPTY)
CTR_I18N_COMMA      := ,

CTR_I18N_INCLUDES   := -I$(CTR_I18N_DIR)/include
CTR_I18N_GEN        := $(CTR_I18N_DIR)/tools/gen_i18n.py

CTR_I18N_SRCS       := $(CTR_I18N_DIR)/src/core/ctr_i18n.c
ifeq ($(CTR_I18N_ENABLE_3DS),1)
CTR_I18N_SRCS       += $(CTR_I18N_DIR)/src/3ds/ctr_i18n_3ds.c
endif
ifeq ($(CTR_I18N_ENABLE_C2D),1)
CTR_I18N_SRCS       += $(CTR_I18N_DIR)/src/c2d/ctr_i18n_c2d.c
endif

# Usage: $(call ctr_i18n_codegen,<locales_dir>,<out_ids.h>,<out_data.c>,<prefix>,<langs_space_sep>,<symbol>)
define ctr_i18n_codegen
$(2) $(3): $(wildcard $(1)/*.json) $(CTR_I18N_GEN)
	@mkdir -p $(dir $(2)) $(dir $(3))
	$(CTR_I18N_PYTHON) $(CTR_I18N_GEN) \
		--locales-dir $(1) \
		--out-ids $(2) \
		--out-data $(3) \
		--prefix $(4) \
		$(if $(strip $(5)),--langs $(subst $(CTR_I18N_SPACE),$(CTR_I18N_COMMA),$(strip $(5))),) \
		$(if $(strip $(6)),--symbol $(strip $(6)),)
endef
