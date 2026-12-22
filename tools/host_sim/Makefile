# host-side balance harness: book_sim.cpp built with g++ on Linux, played by a scripted bot
ROOT := ../..
ENG := $(ROOT)/madnight_engine
TP := $(ENG)/third_party/nugget/third_party
INC := -Ishim -I$(ROOT)/src -I$(ENG)/src -I$(TP)/EASTL/include -I$(TP)/EABase/include/Common
CXXFLAGS := -std=c++20 -O2 -Wall -Wno-unused-variable -Wno-format-truncation -DEA_COMPILER_HAS_INTTYPES $(INC)
BUILD := build

$(BUILD)/play: play.cpp $(ROOT)/src/book_sim.cpp $(ROOT)/src/book_sim.hh $(ENG)/src/rand.cpp
	@mkdir -p $(BUILD)
	g++ $(CXXFLAGS) -o $@ play.cpp $(ROOT)/src/book_sim.cpp $(ENG)/src/rand.cpp

$(BUILD)/rings: rings.cpp $(ROOT)/src/book_sim.cpp $(ROOT)/src/book_sim.hh $(ENG)/src/rand.cpp
	@mkdir -p $(BUILD)
	g++ $(CXXFLAGS) -o $@ rings.cpp $(ROOT)/src/book_sim.cpp $(ENG)/src/rand.cpp

# who rings your phone and when; fails on a call over the player's own or one that never comes
rings: $(BUILD)/rings
	$(BUILD)/rings

$(BUILD)/amounts: amounts.cpp $(ROOT)/src/amount.cpp $(ROOT)/src/amount.hh
	@mkdir -p $(BUILD)
	g++ $(CXXFLAGS) -fsanitize=undefined,address -o $@ amounts.cpp $(ROOT)/src/amount.cpp

# the number type for money and standing, against 128 bit integers
amounts: $(BUILD)/amounts
	$(BUILD)/amounts

run: $(BUILD)/play
	@mkdir -p out
	$(BUILD)/play

clean:
	rm -rf $(BUILD)

.PHONY: run rings amounts clean
