# Configuration
MAKEFLAGS += -j8 # Use all available CPU cores
USBODEHOME = .
STDLIBHOME = $(USBODEHOME)/circle-stdlib
CIRCLEHOME = $(STDLIBHOME)/libs/circle
DEBUG_FLAGS ?=
DIST_DIR = dist
BASE_VERSION = $(shell cat version.txt | head -n 1 | tr -d '\n\r')
BUILD_NUMBER ?= 
BUILD_VERSION = $(if $(BUILD_NUMBER),$(BASE_VERSION)-$(BUILD_NUMBER),$(BASE_VERSION))
BRANCH = $(shell git rev-parse --abbrev-ref HEAD 2>/dev/null || echo "unknown")
COMMIT = $(shell git rev-parse --short HEAD 2>/dev/null || echo "unknown")
ZIP_NAME = usbode-$(BUILD_VERSION)-$(BRANCH)-$(COMMIT).zip
IMG_BASE_NAME = usbode-$(BUILD_VERSION)-$(BRANCH)-$(COMMIT)
# rpi-imager OS list: os-sublist.json in the repo root is the template, the
# filled-in copy is generated during `make release` and shipped as a release
# asset. See scripts/generate-os-sublist.sh for why the image URLs are built
# from the /releases/latest/download/ form rather than the build tag.
OS_SUBLIST_TEMPLATE = os-sublist.json
OS_SUBLIST_OUT = imgout/os-sublist.json
OS_SUBLIST_URL_BASE ?= https://github.com/danifunker/usbode-circle/releases/latest/download
# Read configuration from build-usbode.conf
BUILD_CONF = $(HOME)/build-usbode.conf
PREFIX := $(shell \
	if [ -f "$(BUILD_CONF)" ]; then \
		grep '^PathPrefix=' "$(BUILD_CONF)" 2>/dev/null | cut -d'=' -f2; \
	fi \
)
PREFIX64 := $(shell \
	if [ -f "$(BUILD_CONF)" ]; then \
		grep '^PathPrefix64=' "$(BUILD_CONF)" 2>/dev/null | cut -d'=' -f2; \
	fi \
)
SUPPORTED_RASPPI := $(shell \
	if [ -f "$(BUILD_CONF)" ]; then \
		grep '^supported_rasppi=' "$(BUILD_CONF)" 2>/dev/null | sed 's/supported_rasppi=(//' | sed 's/)//'; \
	fi \
)
SUPPORTED_RASPPI_64 := $(shell \
	if [ -f "$(BUILD_CONF)" ]; then \
		grep '^supported_rasppi_64=' "$(BUILD_CONF)" 2>/dev/null | sed 's/supported_rasppi_64=(//' | sed 's/)//'; \
	fi \
)
# Fallback if PREFIX is empty
ifeq ($(PREFIX),)
PREFIX = arm-none-eabi-
endif
# Fallback if PREFIX64 is empty
ifeq ($(PREFIX64),)
PREFIX64 = aarch64-none-elf-
endif
# Determine architecture mode
ARCH_MODE ?= 32
CURRENT_PREFIX = $(if $(filter 64,$(ARCH_MODE)),$(PREFIX64),$(PREFIX))
CURRENT_SUPPORTED = $(if $(filter 64,$(ARCH_MODE)),$(SUPPORTED_RASPPI_64),$(SUPPORTED_RASPPI))
CURRENT_DIST_DIR = $(if $(filter 64,$(ARCH_MODE)),$(DIST_DIR)64,$(DIST_DIR))
CURRENT_ZIP_NAME = $(if $(filter 64,$(ARCH_MODE)),usbode-$(BUILD_VERSION)-$(BRANCH)-$(COMMIT)-64bit.zip,$(ZIP_NAME))
CURRENT_IMG_NAME = $(if $(filter 64,$(ARCH_MODE)),usbode-$(BUILD_VERSION)-$(BRANCH)-$(COMMIT)-64bit.img,usbode-$(BUILD_VERSION)-$(BRANCH)-$(COMMIT).img)

RASPPI ?= $(if $(CURRENT_SUPPORTED),$(word 1,$(CURRENT_SUPPORTED)),1)
# Fallback if empty
ifeq ($(SUPPORTED_RASPPI),)
SUPPORTED_RASPPI = 1 2 3 4
endif
ifeq ($(SUPPORTED_RASPPI_64),)
SUPPORTED_RASPPI_64 = 4
endif
#If BUILD_NUMBER is set, set it as the env var required for gitinfo.sh
ifneq ($(BUILD_NUMBER),)
export USBODE_BUILD_NUMBER = $(BUILD_NUMBER)
endif

# Define USBODE addon modules (from /addon directory) - gitinfo built separately first
USBODE_ADDONS = sdcardservice cdromservice scsitbservice usbcdgadget \
                shutdown usbmsdgadget \
				lzma zlib lzfse zstd libchdr discimage mdsparser cueparser filelogdaemon \
                webserver ftpserver configservice libsh1106 libssd1306 displayservice cdplayer \
                upgradestatus setupstatus discart tracelab

# Only the Circle addons we actually need
# Note: wlan/firmware is handled specially in circle-deps to avoid re-downloading
CIRCLE_ADDONS = linux Properties display fatfs SDCard wlan

# Module-specific CPPFLAGS
USBCDGADGET_CPPFLAGS = -DUSB_GADGET_VENDOR_ID=0x04da -DUSB_GADGET_DEVICE_ID_CD=0x0d01

.PHONY: all clean-all clean-dist check-config check-vars configure circle-stdlib\
     circle-deps circle-addons usbode-addons kernel dist-files apply-patches reset-patches check-patches\
     generate-buildinfo cleanwlanfirmware

.PHONY: $(USBODE_ADDONS) $(CIRCLE_ADDONS) dist-single multi-arch package release\
	 show-build-info rebuild show-config all-32 all-64 multi-arch-64 package-both\
	 images-dist image-single os-sublist qemu-boot-test\
	 armstub-32 armstub-64 package-32 package-64 image-32 image-64\
	 release-32 release-64

# Generate build info once per build process
generate-buildinfo:
	@echo "Generating build timestamp and version information..."
	@chmod +x scripts/generate-buildinfo.sh
	@scripts/generate-buildinfo.sh
	@if [ ! -f "addon/gitinfo/buildtime.h" ]; then \
		echo "ERROR: buildtime.h was not generated properly"; \
		exit 1; \
	fi
	@echo "Build timestamp generated successfully"

all: generate-buildinfo clean-all clean-dist configure circle-deps circle-addons usbode-addons kernel dist-files

check-vars:
	@if [ -n "$(RASSPI)" ]; then \
		echo "ERROR: Did you mean RASPPI=$(RASSPI) instead of RASSPI=$(RASSPI)?"; \
		exit 1; \
	fi

check-config:
	@if [ ! -f "$(BUILD_CONF)" ]; then \
		echo "Warning: $(BUILD_CONF) not found, using default PREFIX=$(PREFIX)"; \
	else \
		echo "Using PREFIX=$(CURRENT_PREFIX) from $(BUILD_CONF) ($(ARCH_MODE)-bit mode)"; \
	fi

# Patch management targets
apply-patches:
	@echo "Applying patches to submodules..."
	@chmod +x scripts/apply-patches.sh
	@scripts/apply-patches.sh apply

reset-patches:
	@echo "Resetting patches from submodules..."
	@chmod +x scripts/apply-patches.sh
	@scripts/apply-patches.sh reset

check-patches:
	@scripts/apply-patches.sh check

# Configure Circle for target architecture.
# HEAP_BLOCK_BUCKET_SIZES: Circle's heap only recycles freed blocks whose size
# matches a bucket; anything larger than the biggest bucket is lost forever on
# free. The webserver's content and upload-multipart buffers are 1114112 bytes
# (0x110000), so that size is added to the default buckets - without it every
# HTTP request leaks ~1 MB until the device runs out of memory.
configure: check-vars check-config
	@echo "Configuring for RASPPI=$(RASPPI) ($(ARCH_MODE)-bit mode)$(if $(DEBUG_FLAGS), with debug flags: $(DEBUG_FLAGS))"
	@echo "Using PREFIX=$(CURRENT_PREFIX)"
	git submodule update --init --recursive
	@$(MAKE) apply-patches
	cd $(STDLIBHOME) && \
	rm -rf build && \
	mkdir -p build/circle-newlib && \
	if [ "$(RASPPI)" = "4" ]; then \
		./configure -r $(RASPPI) --prefix "$(CURRENT_PREFIX)" $(foreach f,$(DEBUG_FLAGS),-o $(f)) -o OPTIMIZE=O3 -o "HEAP_BLOCK_BUCKET_SIZES=0x40,0x400,0x1000,0x4000,0x10000,0x40000,0x80000,0x110000" -o KERNEL_MAX_SIZE=0x400000 -o MAX_TASKS=40 -o SCREEN_HEADLESS ; \
	else \
		./configure -r $(RASPPI) --prefix "$(CURRENT_PREFIX)" $(foreach f,$(DEBUG_FLAGS),-o $(f)) -o OPTIMIZE=O3 -o "HEAP_BLOCK_BUCKET_SIZES=0x40,0x400,0x1000,0x4000,0x10000,0x40000,0x80000,0x110000" -o KERNEL_MAX_SIZE=0x400000 -o MAX_TASKS=40  -o SCREEN_HEADLESS ; \
	fi

# Build Circle stdlib
circle-stdlib: configure
	@echo "Building Circle stdlib..."
	cd $(STDLIBHOME) && $(MAKE) clean && $(MAKE) all 

# Handle Circle dependencies (firmware and boot files)
#
# The firmware/boot Makefiles fetch blobs from GitHub with plain `wget` and no
# retry. CI builds often and can get rate-limited (HTTP 429)
# by GitHub's raw-file host, so a single throttled download (wget exit 8) would
# otherwise fail the whole multi-arch build. Retry with linear backoff to ride
# out the rate-limit window; `make` re-runs its own `clean` each attempt, so a
# partial download can't leave stale files behind.
#
# The WLAN guard checks for the LAST file the download produces (not the stale
# LICENCE.broadcom_bcm43xx name the old guard used, which is never created) so a
# populated dir — e.g. a restored actions/cache — actually skips the re-download.
circle-deps: circle-stdlib
	@echo "Building Circle dependencies..."
	@if [ ! -f "$(CIRCLEHOME)/addon/wlan/firmware/brcmfmac43455-sdio.raspberrypi,5-model-b.clm_blob" ]; then \
		echo "WLAN firmware not found, downloading..."; \
		cd $(CIRCLEHOME)/addon/wlan/firmware && n=0; \
		until $(MAKE); do \
			n=$$((n+1)); \
			if [ $$n -ge 5 ]; then echo "ERROR: WLAN firmware download failed after 5 attempts (GitHub rate limit?)"; exit 1; fi; \
			w=$$((n*20)); \
			echo "WLAN firmware download failed (attempt $$n/5); retrying in $${w}s..."; \
			sleep $$w; \
		done; \
	else \
		echo "WLAN firmware already exists, skipping download"; \
		cd $(CIRCLEHOME)/addon/wlan && $(MAKE) clean && $(MAKE); \
	fi
	@if [ ! -f "$(CIRCLEHOME)/boot/LICENCE.broadcom" ]; then \
		echo "Building boot files..."; \
		cd $(CIRCLEHOME)/boot && n=0; \
		until $(MAKE); do \
			n=$$((n+1)); \
			if [ $$n -ge 5 ]; then echo "ERROR: boot firmware download failed after 5 attempts (GitHub rate limit?)"; exit 1; fi; \
			w=$$((n*20)); \
			echo "Boot firmware download failed (attempt $$n/5); retrying in $${w}s..."; \
			sleep $$w; \
		done; \
	fi

# Build the two Circle addons we need
circle-addons: circle-deps $(CIRCLE_ADDONS)

$(CIRCLE_ADDONS): circle-deps
	@echo "Building Circle addon: $@"
	cd $(CIRCLEHOME)/addon/$@ && $(MAKE) clean && $(MAKE)

# Build all USBODE addon modules - gitinfo first, then the rest
usbode-addons: circle-addons gitinfo $(USBODE_ADDONS)

# Build gitinfo first (generates headers needed by other modules)
gitinfo: circle-addons
	@echo "Building USBODE addon: $@"
	cd addon/$@ && $(MAKE) clean && $(MAKE)

# Special rule for usbcdgadget with custom CPPFLAGS
usbcdgadget: gitinfo
	@echo "Building usbcdgadget with custom flags..."
	cd addon/$@ && $(MAKE) clean && $(MAKE) EXTRA_CPPFLAGS="$(USBCDGADGET_CPPFLAGS)"

# General rule for other USBODE addon modules
$(filter-out usbcdgadget,$(USBODE_ADDONS)): gitinfo
	@echo "Building USBODE addon: $@"
	cd addon/$@ && $(MAKE) clean && $(MAKE)

armstub:
	@echo "Building armstub for Raspberry Pi 4 ($(ARCH_MODE)-bit)..."
	cd $(CIRCLEHOME) && ./configure -r 4 -f -p $(PREFIX)
	cd $(CIRCLEHOME)/boot/armstub && $(MAKE) clean
	echo PREFIX64=$(PREFIX64) >> $(CIRCLEHOME)/Config.mk
	cd $(CIRCLEHOME)/boot/armstub && $(MAKE)
	@echo "armstub build complete."

# Single-architecture armstubs, so a 32-bit-only or 64-bit-only build needs
# just its own toolchain (`armstub` above always builds both). The prefix is
# passed on the command line, overriding whatever ../../Config.mk says.
armstub-32:
	@echo "Building armstub7-rpi4.bin (32-bit)..."
	cd $(CIRCLEHOME)/boot/armstub && rm -f armstub7-rpi4.* && \
		$(MAKE) PREFIX=$(PREFIX) armstub7-rpi4.bin

armstub-64:
	@echo "Building armstub8-rpi4.bin (64-bit)..."
	cd $(CIRCLEHOME)/boot/armstub && rm -f armstub8-rpi4.* && \
		$(MAKE) PREFIX64=$(PREFIX64) armstub8-rpi4.bin

# Build final kernel
kernel: usbode-addons
	@echo "Building final kernel..."
	cd src && $(MAKE) clean && $(MAKE) V=1

dist-single: check-vars kernel clean-dist generate-buildinfo
	@echo "Creating single-architecture distribution package for RASPPI=$(RASPPI) ($(ARCH_MODE)-bit)..."
	
	# Copy kernel files for current RASPPI architecture
	cp src/kernel*.img $(CURRENT_DIST_DIR)/

	@if [ "$(RASPPI)" = "4" ]; then \
		echo "Building armstub for Raspberry Pi 4 ($(ARCH_MODE)-bit)..."; \
		cd $(CIRCLEHOME); \
		./configure -r 4 -p $(CURRENT_PREFIX) -f; \
		cd boot/armstub && $(MAKE) clean; \
		$(MAKE); \
		cd ../../../../../; \
		cp $(CIRCLEHOME)/boot/armstub/armstub*.bin $(CURRENT_DIST_DIR)/; \
	else \
		echo "No specific armstub build for RASPPI=$(RASPPI) ($(ARCH_MODE)-bit), skipping armstub copy";\
	fi

	# Call the existing dist target (without kernel dependency)
	@$(MAKE) dist-files ARCH_MODE=$(ARCH_MODE)

dist-files:
	@echo "Creating distribution package ($(ARCH_MODE)-bit)..."
	@echo "Platform Specific Builds Complete Successfully, copying general files to $(CURRENT_DIST_DIR)"
	@mkdir -p $(CURRENT_DIST_DIR)
	# Copy configuration files
	cp LICENSE $(CURRENT_DIST_DIR)/
	cp sdcard/wpa_supplicant.conf $(CURRENT_DIST_DIR)/
	cp sdcard/cmdline.txt $(CURRENT_DIST_DIR)/
	
	# Create and populate images directory
	mkdir -p $(CURRENT_DIST_DIR)/images
	cp sdcard/image.iso.gz $(CURRENT_DIST_DIR)/images/
	gunzip $(CURRENT_DIST_DIR)/images/image.iso.gz
	
	# Create and populate system directory
	mkdir -p $(CURRENT_DIST_DIR)/system
	cp sdcard/test.pcm.gz $(CURRENT_DIST_DIR)/system/
	gunzip $(CURRENT_DIST_DIR)/system/test.pcm.gz
	
	# Create firmware directory
	mkdir -p $(CURRENT_DIST_DIR)/firmware
	
	# Convert CHD files if chdman is available
	@if command -v chdman >/dev/null 2>&1; then \
		echo "Using chdman to convert CHD files"; \
		chdman extractcd -i sdcard/usbode-audio-test.chd -o $(CURRENT_DIST_DIR)/images/usbode-audio-sampler.cue; \
	else \
		echo "chdman not found, skipping CHD conversion"; \
	fi
	
	# Copy firmware files
	cp $(CIRCLEHOME)/addon/wlan/firmware/* $(CURRENT_DIST_DIR)/firmware/
	rm -f $(CURRENT_DIST_DIR)/firmware/Makefile
	
	# Copy boot files
	mkdir -p $(CURRENT_DIST_DIR)/overlays
	cp $(CIRCLEHOME)/boot/bootcode.bin $(CURRENT_DIST_DIR)/
	@for f in start.elf start4.elf; do \
		if [ -f "$(CIRCLEHOME)/boot/$$f" ]; then cp "$(CIRCLEHOME)/boot/$$f" $(CURRENT_DIST_DIR)/; fi; \
	done
	@for f in fixup.dat fixup4.dat; do \
		if [ -f "$(CIRCLEHOME)/boot/$$f" ]; then cp "$(CIRCLEHOME)/boot/$$f" $(CURRENT_DIST_DIR)/; fi; \
	done
	cp $(CIRCLEHOME)/boot/bcm*.dtb $(CURRENT_DIST_DIR)/
	cp $(CIRCLEHOME)/boot/bcm*.dtbo $(CURRENT_DIST_DIR)/overlays
	cp $(CIRCLEHOME)/boot/LICENCE.broadcom $(CURRENT_DIST_DIR)/
	cp $(CIRCLEHOME)/boot/COPYING.linux $(CURRENT_DIST_DIR)/firmware/

	# Create config.txt based on architecture
	@if [ "$(ARCH_MODE)" = "64" ]; then \
		echo "Using 64-bit config"; \
		cp $(CIRCLEHOME)/boot/config64.txt $(CURRENT_DIST_DIR)/config.txt; \
	else \
		echo "Using 32-bit config"; \
		cp $(CIRCLEHOME)/boot/config32.txt $(CURRENT_DIST_DIR)/config.txt; \
	fi
	# Remove problematic lines from pi4 config.txt
	sed -i.bak -e 's/^\(max_framebuffers=2\)/#\1/' $(CURRENT_DIST_DIR)/config.txt && rm $(CURRENT_DIST_DIR)/config.txt.bak
	# Remove problematic [pi3+] section from config.txt
	sed -i.bak '/^\[pi3+\]$$/,/^kernel=kernel8\.img$$/{/^$$/d; d;}' $(CURRENT_DIST_DIR)/config.txt && rm $(CURRENT_DIST_DIR)/config.txt.bak
	cat sdcard/config-usbode.txt >> $(CURRENT_DIST_DIR)/config.txt
	cp sdcard/config-options.txt $(CURRENT_DIST_DIR)/
	cp sdcard/cmdline.txt $(CURRENT_DIST_DIR)/

	# Copy theme directory
	cp -r sdcard/themes $(CURRENT_DIST_DIR)/
	
	# Create zip file
	@echo "Creating $(CURRENT_ZIP_NAME)..."
	@cd $(CURRENT_DIST_DIR) && zip -r ../$(CURRENT_ZIP_NAME) . -x "images/*" "images/**" "config.txt" "cmdline.txt" "wpa_supplicant.conf"
	@echo "Built $(CURRENT_ZIP_NAME). Copy the contents of the zip file to a freshly formatted SDCard (FAT32 or EXFAT) and try the build!"

# Clean everything
clean-all:
	@echo "Cleaning all modules..."
	@rm -rf $(DIST_DIR) $(DIST_DIR)64
	@rm -f usbode*.zip
	@cd src && $(MAKE) clean
	@for module in $(USBODE_ADDONS); do \
		 echo "Cleaning addon/$$module"; \
		 cd addon/$$module && $(MAKE) clean; \
		 cd ../..; \
	done
	@for addon in $(CIRCLE_ADDONS); do \
	echo "Cleaning $(CIRCLEHOME)/addon/$$addon"; \
	echo "Current Folder is: $$(pwd)"; \
	if [ -d "$(CIRCLEHOME)/addon/$$addon" ]; then \
		 echo "Directory exists: $(CIRCLEHOME)/addon/$$addon"; \
		 cd "$(CIRCLEHOME)/addon/$$addon" && $(MAKE) clean; \
	else \
		 echo "Directory missing: $(CIRCLEHOME)/addon/$$addon"; \
		 ls -l "$(CIRCLEHOME)/addon/"; \
	fi; \
	cd ../..; \
	done
	@cd $(STDLIBHOME) && $(MAKE) clean

# Override Circle's clean to call our clean-all
clean: clean-all

# Clean distribution files and prepare fresh dist directory
clean-dist:
	@echo "Cleaning distribution directory ($(ARCH_MODE)-bit)..."
	@rm -rf $(CURRENT_DIST_DIR)
	@rm -f $(CURRENT_ZIP_NAME)
	@mkdir -p $(CURRENT_DIST_DIR)

clean-imagesfolder: 
	@echo "Cleaning images folder after build..."
	@rm -rf ./dist/images
	@rm -rf ./dist64/images
	@rm -rf ./dist/wpa_supplicant.conf
	@rm -rf ./dist64/wpa_supplicant.conf
	@rm -rf ./dist/cmdline.txt
	@rm -rf ./dist64/cmdline.txt
	@rm -rf ./dist/config.txt
	@rm -rf ./dist64/config.txt

# Clean WLAN firmware files (forces re-download on next build)
cleanwlanfirmware:
	@echo "Cleaning WLAN firmware files..."
	@cd $(CIRCLEHOME)/addon/wlan/firmware && $(MAKE) clean
	@echo "WLAN firmware cleaned. Next build will re-download firmware files."

# 32-bit specific targets
all-32: 
	@$(MAKE) multi-arch ARCH_MODE=32

# 64-bit specific targets  
all-64: 
	@$(MAKE) multi-arch-64 ARCH_MODE=64

# Multi-architecture build for 32-bit
multi-arch: clean-dist generate-buildinfo
	@for arch in $(SUPPORTED_RASPPI); do \
		echo "Building for RASPPI=$$arch (32-bit)$(if $(DEBUG_FLAGS), with debug flags: $(DEBUG_FLAGS))"; \
		if ! $(MAKE) RASPPI=$$arch ARCH_MODE=32 DEBUG_FLAGS="$(DEBUG_FLAGS)" configure circle-deps circle-addons usbode-addons kernel; then \
			echo "ERROR: Build failed for RASPPI=$$arch (32-bit)"; \
			exit 1; \
		fi; \
		if ! cp src/kernel*.img $(CURRENT_DIST_DIR)/; then \
			echo "ERROR: Failed to copy kernel files for RASPPI=$$arch (32-bit)"; \
			exit 1; \
		fi; \
		if [ -f "$(CIRCLEHOME)/boot/armstub/armstub7-rpi4.bin" ]; then \
			echo "Copying armstub7-rpi4.bin for RASPPI=$$arch (32-bit)"; \
			cp $(CIRCLEHOME)/boot/armstub/armstub7-rpi4.bin $(CURRENT_DIST_DIR)/; \
		fi; \
	done
	@$(MAKE) dist-files ARCH_MODE=32 CURRENT_DIST_DIR=dist

# Multi-architecture build for 64-bit
multi-arch-64: clean-dist generate-buildinfo
	@for arch in $(SUPPORTED_RASPPI_64); do \
		echo "Building for RASPPI=$$arch (64-bit)$(if $(DEBUG_FLAGS), with debug flags: $(DEBUG_FLAGS))"; \
		if ! $(MAKE) RASPPI=$$arch ARCH_MODE=64 DEBUG_FLAGS="$(DEBUG_FLAGS)" configure circle-deps circle-addons usbode-addons kernel; then \
			echo "ERROR: Build failed for RASPPI=$$arch (64-bit)"; \
			exit 1; \
		fi; \
		if ! cp src/kernel*.img $(CURRENT_DIST_DIR)/; then \
			echo "ERROR: Failed to copy kernel files for RASPPI=$$arch (64-bit)"; \
			exit 1; \
		fi; \
		if [ -f "$(CIRCLEHOME)/boot/armstub/armstub8-rpi4.bin" ]; then \
			echo "Copying armstub8-rpi4.bin for RASPPI=$$arch (64-bit)"; \
			cp $(CIRCLEHOME)/boot/armstub/armstub8-rpi4.bin $(CURRENT_DIST_DIR)/; \
		fi; \
	done
	@$(MAKE) dist-files ARCH_MODE=64

# Build both 32-bit and 64-bit packages
package-both: armstub
	@echo "Building both 32-bit and 64-bit packages..."
	@$(MAKE) multi-arch ARCH_MODE=32 CURRENT_DIST_DIR=dist
	@$(MAKE) multi-arch-64 ARCH_MODE=64 CURRENT_DIST_DIR=dist64


package: package-both

# One architecture only, e.g. for CI jobs that build 32-bit and 64-bit on
# separate runners. `make package` is still package-32 + package-64.
package-32: armstub-32
	@$(MAKE) multi-arch ARCH_MODE=32 CURRENT_DIST_DIR=dist

package-64: armstub-64
	@$(MAKE) multi-arch-64 ARCH_MODE=64 CURRENT_DIST_DIR=dist64

release: 
	@if [ -z "$(BUILD_NUMBER)" ]; then \
		echo "Error: BUILD_NUMBER not set. Use: make release BUILD_NUMBER=123"; \
		exit 1; \
	fi
	@$(MAKE) package BUILD_NUMBER="$(BUILD_NUMBER)"
	@$(MAKE) images-dist
	@$(MAKE) os-sublist BUILD_NUMBER="$(BUILD_NUMBER)"

image-single:
	@echo "Creating image distribution package..."
	@mkdir -p $(CURRENT_DIST_DIR)/../imgout
	@scripts/create-img.sh -s $(CURRENT_DIST_DIR) -o $(CURRENT_DIST_DIR)/../imgout -n $(CURRENT_IMG_NAME)
	@echo "Image distribution package $(CURRENT_IMG_NAME) created in $(CURRENT_DIST_DIR)/../imgout"

image-32:
	@$(MAKE) image-single ARCH_MODE=32 CURRENT_DIST_DIR=dist CURRENT_IMG_NAME=$(IMG_BASE_NAME).img

image-64:
	@$(MAKE) image-single ARCH_MODE=64 CURRENT_DIST_DIR=dist64 CURRENT_IMG_NAME=$(IMG_BASE_NAME)-64bit.img

# Sequential on purpose: both images use loop devices and sudo mounts.
images-dist:
	@$(MAKE) image-32
	@$(MAKE) image-64

# Half of `make release` for one architecture: kernels, zip and image.
# Generating os-sublist needs both images, so it is left to whoever joins
# the two halves (`make os-sublist`, run by CI's assemble job).
release-32 release-64:
	@if [ -z "$(BUILD_NUMBER)" ]; then \
		echo "Error: BUILD_NUMBER not set. Use: make $@ BUILD_NUMBER=123"; \
		exit 1; \
	fi
	@$(MAKE) package-$(@:release-%=%) BUILD_NUMBER="$(BUILD_NUMBER)"
	@$(MAKE) image-$(@:release-%=%)

# Fill in the rpi-imager OS list from the images images-dist just built, so
# the sizes and checksums always describe the exact bytes being released.
os-sublist:
	@echo "Generating rpi-imager OS list..."
	@chmod +x scripts/generate-os-sublist.sh
	@scripts/generate-os-sublist.sh \
		--template $(OS_SUBLIST_TEMPLATE) \
		--img32 imgout/$(IMG_BASE_NAME).img.xz \
		--img64 imgout/$(IMG_BASE_NAME)-64bit.img.xz \
		--url-base $(OS_SUBLIST_URL_BASE) \
		--output $(OS_SUBLIST_OUT)

show-build-info:
	@echo "BASE_VERSION = $(BASE_VERSION)"
	@echo "BUILD_NUMBER = $(BUILD_NUMBER)"
	@echo "BUILD_VERSION = $(BUILD_VERSION)"
	@echo "BRANCH = $(BRANCH)"
	@echo "COMMIT = $(COMMIT)"
	@echo "ZIP_NAME = $(ZIP_NAME)"


# Development helpers
rebuild: clean-all all

# Boot-test the built dist trees under QEMU - the same script CI runs
# (32-bit first, then 64-bit, like the pipeline). Needs the packaged trees
# from `make package` (or a full `make release`) plus qemu-system-arm,
# mtools and python3 on this machine; see tests/qemu-boot/README.md.
qemu-boot-test:
	./tests/qemu-boot/run-boot-test.sh --preset 32bit --dist $(DIST_DIR)   --buildinfo buildinfo.json --out qemu-boot-out
	./tests/qemu-boot/run-boot-test.sh --preset 64bit --dist $(DIST_DIR)64 --buildinfo buildinfo.json --out qemu-boot-out

# Show what we're building
show-config:
	@echo "Current ARCH_MODE = $(ARCH_MODE)"
	@echo "Current RASPPI = $(RASPPI)"
	@echo "SUPPORTED_RASPPI = $(SUPPORTED_RASPPI)"
	@echo "SUPPORTED_RASPPI_64 = $(SUPPORTED_RASPPI_64)"
	@echo "PREFIX = $(PREFIX)"
	@echo "PREFIX64 = $(PREFIX64)"
	@echo "CURRENT_PREFIX = $(CURRENT_PREFIX)"
	@echo "DEBUG_FLAGS = $(DEBUG_FLAGS)"
	@echo "CIRCLE_ADDONS = $(CIRCLE_ADDONS)"
	@echo "USBODE_ADDONS = $(USBODE_ADDONS)"
	@echo "USBCDGADGET_CPPFLAGS = $(USBCDGADGET_CPPFLAGS)"
	@echo "CURRENT_DIST_DIR = $(CURRENT_DIST_DIR)"
	@echo "CURRENT_ZIP_NAME = $(CURRENT_ZIP_NAME)"
	@echo "CURRENT_IMG_NAME = $(CURRENT_IMG_NAME)"
