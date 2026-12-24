# SPDX-License-Identifier: Apache-2.0

OPLUS_CAMERA_PATH := vendor/oplus/camera

include vendor/oplus/camera-blobs/camera-blobs-vendor.mk
PRODUCT_PACKAGES := $(filter-out FileEncryption,$(PRODUCT_PACKAGES))

PRODUCT_PACKAGES += \
    android.hardware.graphics.common-V3-ndk.vendor \
    init.oplus.camera.rc \
    lemonadep_oplus_camera_provider_init \
    liboplus-uah-client \
    OplusCameraUkrainianOverlay \
    OplusPermissions

PRODUCT_DEXPREOPT_SPEED_APPS += OplusCamera
PRODUCT_BOOT_JARS += oplus-support-wrapper

PRODUCT_COPY_FILES += \
    $(OPLUS_CAMERA_PATH)/configs/permissions/oplus_google_lens_config.xml:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/permissions/oplus_google_lens_config.xml \
    $(OPLUS_CAMERA_PATH)/configs/permissions/privapp-permissions-oplus.xml:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/permissions/privapp-permissions-oplus.xml \
    $(OPLUS_CAMERA_PATH)/configs/sysconfig/hiddenapi-package-oplus-whitelist.xml:$(TARGET_COPY_OUT_SYSTEM)/etc/sysconfig/hiddenapi-package-oplus-whitelist.xml

PRODUCT_PRODUCT_PROPERTIES += \
    persist.sys.oplus.anim_level=1 \
    ro.com.google.lens.oem_camera_package=com.oplus.camera \
    ro.com.google.lens.oem_image_package=com.oneplus.gallery \
    ro.oplus.audio.effect.type=dolby

PRODUCT_SYSTEM_PROPERTIES += ro.camera.oplus_compat=true

$(call soong_config_set_bool,oplus_fwk,oos_camera,true)
$(call soong_config_set,camera,package_name,com.oplus.packageName)
$(call soong_config_set_bool,camera,override_format_from_reserved,true)

# Install the 9 Pro camera configs before the stock vendor copies.
include $(OPLUS_CAMERA_PATH)/devices/lemonadep.mk
