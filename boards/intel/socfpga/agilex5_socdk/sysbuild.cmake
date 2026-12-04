# SPDX-FileCopyrightText: Copyright (c) 2026 Altera Corporation
# SPDX-License-Identifier: Apache-2.0

if(SB_CONFIG_BOOTLOADER_MCUBOOT)
  # The image slots are on the NAND board, so MCUboot needs its shield as well
  string(REPLACE " " ";" agilex5_socdk_shields "${SHIELD}")
  if("altera_agilex5_nand" IN_LIST agilex5_socdk_shields AND NOT DEFINED mcuboot_SHIELD)
    set(mcuboot_SHIELD altera_agilex5_nand CACHE INTERNAL "Shield of the MCUboot image")
  endif()
endif()
