# Run from the repository root in an ESP-IDF terminal.
unexport IDF_TARGET
.NOTPARALLEL:

-include Makefile.local

CONTROLLER = idf.py -C controller -D IDF_TARGET=esp32s3 -D ADA_ATHOM_TEST=OFF
CONTROLLER_ATHOM = idf.py -C controller -B "$(CURDIR)/controller/build-athom" \
    -D IDF_TARGET=esp32s3 -D ADA_ATHOM_TEST=ON
CONTROLLER_ATHOM_PORT = $(CONTROLLER_PORT)
CONTROLLER_ATHOM_MAC = $(CONTROLLER_MAC)
RECEIVER_S3 = idf.py -C receiver -D IDF_TARGET=esp32s3 -D ADA_RECEIVER_BOARD=breadboard
RECEIVER_C3 = idf.py -C receiver -B "$(CURDIR)/receiver/build-esp32c3" \
    -D ADA_RECEIVER_BOARD=breadboard \
    -D IDF_TARGET=esp32c3 -D SDKCONFIG="$(CURDIR)/receiver/sdkconfig.esp32c3"
ATHOM_RX_BUILD = $(CURDIR)/receiver/build-athom-c3
TEST_S3 = idf.py -C tests/target -B "$(CURDIR)/tests/target/build-esp32s3" \
    -D IDF_TARGET=esp32s3 -D SDKCONFIG="$(CURDIR)/tests/target/sdkconfig"
TEST_C3 = idf.py -C tests/target -B "$(CURDIR)/tests/target/build-esp32c3" \
    -D IDF_TARGET=esp32c3 -D SDKCONFIG="$(CURDIR)/tests/target/sdkconfig.esp32c3"

IMAGES := controller controller-athom receiver-s3 receiver-c3 test-s3 test-c3
FLASH_TARGETS := $(addprefix flash-,$(IMAGES))
MONITOR_TARGETS := $(addprefix monitor-,$(IMAGES))

.PHONY: build size test check help $(IMAGES) $(FLASH_TARGETS) $(MONITOR_TARGETS)

build: controller receiver-s3 receiver-c3

controller flash-controller monitor-controller: IMAGE = CONTROLLER
controller-athom flash-controller-athom monitor-controller-athom: IMAGE = CONTROLLER_ATHOM
receiver-s3 flash-receiver-s3 monitor-receiver-s3: IMAGE = RECEIVER_S3
receiver-c3 flash-receiver-c3 monitor-receiver-c3: IMAGE = RECEIVER_C3
test-s3 flash-test-s3 monitor-test-s3: IMAGE = TEST_S3
test-c3 flash-test-c3 monitor-test-c3: IMAGE = TEST_C3

$(IMAGES):
	$($(IMAGE)) build

.PHONY: migration-c3
migration-c3:
	@python3 migration/password.py
	idf.py -C migration -D IDF_TARGET=esp32c3 build
	wc -c migration/build/ada_migration.bin

.PHONY: athom-c3
athom-c3:
	@test -s migration/password.local.hpp || { echo "Missing migration password"; exit 1; }
	idf.py -C athom -D IDF_TARGET=esp32c3 build
	wc -c athom/build/ada_athom_test.bin

.PHONY: receiver-athom-c3
receiver-athom-c3:
	@test -s migration/password.local.hpp || { echo "Restore the local migration password header"; exit 1; }
	idf.py -C receiver -B "$(ATHOM_RX_BUILD)" -D IDF_TARGET=esp32c3 \
	    -D ADA_RECEIVER_BOARD=athom -D SDKCONFIG="$(ATHOM_RX_BUILD)/sdkconfig" build
	wc -c "$(ATHOM_RX_BUILD)/ada_athom_rx.bin"

size: build
	wc -c controller/build/controller.bin receiver/build/receiver.bin \
	    receiver/build-esp32c3/receiver.bin

test:
	cmake -S tests/host -B tests/build-host
	cmake --build tests/build-host
	ctest --test-dir tests/build-host --output-on-failure --no-tests=error

check: test build test-s3 test-c3 receiver-athom-c3 controller-athom

DEVICE_PORT = $(if $(PORT),$(PORT),$($(IMAGE)_PORT))
DEVICE_MAC = $($(IMAGE)_MAC)

$(FLASH_TARGETS):
	@python3 tools/check_board.py "$(DEVICE_PORT)" "$(DEVICE_MAC)"
	$($(IMAGE)) -p "$(DEVICE_PORT)" app-flash

$(MONITOR_TARGETS):
	@test -n "$(DEVICE_PORT)" || { echo "Missing port in Makefile.local or PORT=..."; exit 1; }
	$($(IMAGE)) -p "$(DEVICE_PORT)" monitor

help:
	@echo "make controller-athom   Build S3 manual SET/Fade test (no flash)"
	@echo "make receiver-athom-c3  Build the Athom receiver only (no flash)"
	@echo "make athom-c3           Build the LB10-12W test app only (no flash)"
	@echo "make migration-c3       Build C3 migration app only (no flash)"
	@echo "make / make build       Build all three firmware images"
	@echo "make size               Build firmware and show binary sizes"
	@echo "make test               Build and run host tests"
	@echo "make check              Run host tests and build all seven images"
	@echo "make <image>            Build one image"
	@echo "make flash-<image>      Check MAC and flash application only"
	@echo "make monitor-<image>    Open serial monitor"
	@echo "Images: $(IMAGES)"
	@echo "Ports: Makefile.local or PORT=/dev/..."
