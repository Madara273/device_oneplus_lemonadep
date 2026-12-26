#
# Copyright (C) 2021-2026 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

# AAPT
PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := xxxhdpi

# Alert slider
PRODUCT_PACKAGES += \
    KeyHandler \
    tri-state-key-calibrate

# Audio
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/audio/audio_platform_info_intcodec.xml:$(TARGET_COPY_OUT_ODM)/etc/audio_platform_info.xml \
    $(LOCAL_PATH)/audio/audio_platform_info_intcodec.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_lahaina/audio_platform_info_intcodec.xml \
    $(LOCAL_PATH)/audio/mixer_paths.xml:$(TARGET_COPY_OUT_ODM)/etc/mixer_paths.xml \
    $(LOCAL_PATH)/audio/mixer_paths.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_lahaina/mixer_paths.xml \
    $(LOCAL_PATH)/audio/sound_trigger_mixer_paths.xml:$(TARGET_COPY_OUT_ODM)/etc/sound_trigger_mixer_paths.xml \
    $(LOCAL_PATH)/audio/sound_trigger_mixer_paths.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_lahaina/sound_trigger_mixer_paths.xml \
    $(LOCAL_PATH)/audio/sound_trigger_platform_info.xml:$(TARGET_COPY_OUT_ODM)/etc/sound_trigger_platform_info.xml \
    $(LOCAL_PATH)/audio/sound_trigger_platform_info.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_lahaina/sound_trigger_platform_info.xml

# Boot animation
TARGET_SCREEN_HEIGHT := 2412
TARGET_SCREEN_WIDTH := 1080

# Camera
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/media/media_profiles_vendor.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_profiles_vendor.xml

# Display
# Keep Scudo for SurfaceFlinger and the Qualcomm display HALs.
$(call soong_config_set_bool,BIONIC,use_jemalloc_for_display_stack,false)

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/configs/display/displayconfig.xml:$(TARGET_COPY_OUT_VENDOR)/etc/displayconfig/display_id_4630946292801050754.xml

# OOS Camera and Gallery
ifneq ($(wildcard vendor/oplus/camera/opluscamera.mk),)
ifneq ($(wildcard vendor/oplus/camera-blobs/camera-blobs-vendor.mk),)
$(call inherit-product, device/oneplus/lemonadep/oos-camera.mk)
endif
endif

# MatrixxDiagnostic kernel controls
PRODUCT_PACKAGES += matrixx-wifi-monitor

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/init/init.matrixx.tuning.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.matrixx.tuning.rc \
    $(LOCAL_PATH)/init/init.matrixx.tuning-labels.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/init.matrixx.tuning-labels.rc

# Lineage Health
$(call soong_config_set,lineage_health,charging_control_charging_path,/sys/class/oplus_chg/battery/chg_enable)

# NFC
PRODUCT_PACKAGES += \
    android.hardware.nfc-service.nxp \
    com.android.nfc_extras \
    Tag

PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.nfc.ese.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.ese.xml \
    frameworks/native/data/etc/android.hardware.nfc.hce.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.hce.xml \
    frameworks/native/data/etc/android.hardware.nfc.hcef.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.hcef.xml \
    frameworks/native/data/etc/android.hardware.nfc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.xml \
    frameworks/native/data/etc/android.hardware.se.omapi.ese.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.se.omapi.ese.xml \
    frameworks/native/data/etc/android.hardware.se.omapi.uicc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.se.omapi.uicc.xml \
    frameworks/native/data/etc/com.android.nfc_extras.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/com.android.nfc_extras.xml \
    frameworks/native/data/etc/com.nxp.mifare.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/com.nxp.mifare.xml

# Overlays
DEVICE_PACKAGE_OVERLAYS += \
    $(LOCAL_PATH)/overlay-lineage

PRODUCT_PACKAGES += \
    KeyHandlerResTarget \
    OPlusFrameworksResTarget \
    OPlusLauncher3ResTarget \
    OPlusSettingsProviderResTarget \
    OPlusSettingsResTarget \
    OPlusSystemUIResTarget

# PowerShare
PRODUCT_PACKAGES += \
    vendor.lineage.powershare-service.oplus

# Sakura Beyond
# Android 16 has no kernel requirements for Linux 7.4 to check against.
ifeq ($(MATRIXX_LEMONADEP_KERNEL),7.4)
PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false

# A 7.4-only build with an older BPF loader can opt into uname().
ifeq ($(MATRIXX_LEMONADEP_BPF_USE_UNAME),true)
PRODUCT_PRODUCT_PROPERTIES += ro.bpf.kver_override=
endif
endif

# Soong namespaces
PRODUCT_SOONG_NAMESPACES += \
    $(LOCAL_PATH)

# USB Bluetooth firmware
# Use the shared linux-firmware module for RTL8822CU.
PRODUCT_PACKAGES += \
    lemonadep_bt_firmware_realtek \
    linux_firmware_btusb-r8822cu

# USB Wi-Fi firmware
# Use the shared linux-firmware modules for RT2800USB and RTL8822C.
PRODUCT_PACKAGES += \
    lemonadep_wifi_firmware_ath9k_htc \
    lemonadep_wifi_firmware_ath9k_htc_legacy \
    lemonadep_wifi_firmware_mt76x0 \
    lemonadep_wifi_firmware_ralink \
    lemonadep_wifi_firmware_ralink_mediatek \
    lemonadep_wifi_firmware_rtlwifi \
    lemonadep_wifi_firmware_rtw88 \
    linux_firmware_rt2800usb \
    linux_firmware_rtw88-rtw8822c

# Inherit from the common OEM chipset makefile.
$(call inherit-product, device/oneplus/sm8350-common/common.mk)

# Inherit from the proprietary files makefile.
$(call inherit-product, vendor/oneplus/lemonadep/lemonadep-vendor.mk)
