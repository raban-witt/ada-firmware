include Makefile.local
.PHONY: ada-bench-flash
ada-bench-flash:
	@test -f "$(ADA_BENCH_PROJECT)/main/src/wire.hpp"
	@python3 tools/check_board.py "$(CONTROLLER_PORT)" "$(CONTROLLER_MAC)"
	idf.py -C "$(ADA_BENCH_PROJECT)" -D IDF_TARGET=esp32s3 -p "$(CONTROLLER_PORT)" app-flash
