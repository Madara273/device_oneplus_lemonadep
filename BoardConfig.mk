#
# Copyright (C) 2021-2023 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

# Use only the primary ARM64 architecture for this device.
TARGET_BOARD_64_BIT_ONLY := true

# Include the common OEM chipset BoardConfig.
include device/oneplus/sm8350-common/BoardConfigCommon.mk

DEVICE_PATH := device/oneplus/lemonadep

# Show our own builder name in the kernel version.
TARGET_KERNEL_ADDITIONAL_FLAGS += KBUILD_BUILD_USER=Madara KBUILD_BUILD_HOST=273

# Select Sakura Beyond with MATRIXX_LEMONADEP_KERNEL=7.3.
ifeq ($(MATRIXX_LEMONADEP_KERNEL),7.3)
TARGET_KERNEL_SOURCE := kernel/oneplus/sm8350-beyond
TARGET_KERNEL_CONFIG := sakura-beyond_defconfig
BOARD_CUSTOM_DTBIMG_MK := $(DEVICE_PATH)/sakura-beyond-images.mk
BOARD_CUSTOM_DTBOIMG_MK := $(DEVICE_PATH)/sakura-beyond-images.mk
endif

# Display
TARGET_SCREEN_DENSITY := 420

# HIDL
DEVICE_MANIFEST_FILE += $(DEVICE_PATH)/manifest.xml

# OOS Camera and Gallery
ifneq ($(wildcard vendor/oplus/camera/sepolicy/SEPolicy.mk),)
ifneq ($(wildcard vendor/oplus/camera-blobs/camera-blobs-vendor.mk),)
include vendor/oplus/camera/sepolicy/SEPolicy.mk
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/oos-camera
endif
endif

# Sakura Beyond
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/sakura-beyond

# MatrixxDiagnostic
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/matrixx-diagnostic
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/matrixx-diagnostic-system

# Properties
TARGET_VENDOR_PROP += $(DEVICE_PATH)/vendor.prop

# Recovery
TARGET_RECOVERY_UI_MARGIN_HEIGHT := 103

# Include the proprietary files BoardConfig.
include vendor/oneplus/lemonadep/BoardConfigVendor.mk
