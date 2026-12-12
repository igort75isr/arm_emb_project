# Builds every part of the parking system. Each part has its own Makefile.
PARTS := common src db price_updater

.PHONY: all local beaglebone ut clean

all:
	@for part in $(PARTS); do $(MAKE) --no-print-directory -C $$part || exit 1; done

local:
	$(MAKE) BOARD=local

# The BeagleBone build has only the server.
beaglebone:
	$(MAKE) BOARD=beaglebone PARTS="common src"

UT_DIR := $(CURDIR)/build/local-ut

ut:
	$(MAKE) BOARD=local LOCAL_UT=1 PARTS="$(PARTS) test/unit" all
	$(UT_DIR)/unit-tests
	PARKING_BUILD_DIR="$(UT_DIR)" PARKING_SERVER="$(UT_DIR)/parking-server" \
		python3 -m unittest discover -s test -p 'test_*.py' -v

clean:
	rm -rf build
	find test -type d -name __pycache__ -prune -exec rm -rf {} +
