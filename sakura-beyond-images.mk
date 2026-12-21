# SPDX-License-Identifier: Apache-2.0

# The kernel build defines the DTB and DTBO order expected by the bootloader.
ifndef LEMONADEP_BEYOND_IMAGES_INCLUDED
LEMONADEP_BEYOND_IMAGES_INCLUDED := true

$(INSTALLED_DTBIMAGE_TARGET): $(TARGET_PREBUILT_INT_KERNEL)
	$(call make-kernel-target,dtb.img dtbo.img)
	$(hide) cp $(KERNEL_OUT)/arch/$(KERNEL_ARCH)/boot/dtb.img $@

$(BOARD_PREBUILT_DTBOIMAGE): $(INSTALLED_DTBIMAGE_TARGET)
	$(hide) mkdir -p $(dir $@)
	$(hide) cp $(KERNEL_OUT)/arch/$(KERNEL_ARCH)/boot/dtbo.img $@

endif
