IMAGE ?= sujiahong/centos7-cpp-dev:v6
BUILD_DIR ?= build/linux-amd64
CXXFLAGS ?= -std=c++11

PROGRAMS := $(patsubst %.cpp,$(BUILD_DIR)/%,$(wildcard test*.cpp base/test*.cpp))
NET_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(wildcard net/base/*.cpp net/tcp/*.cpp))

.PHONY: linux-amd64 all

linux-amd64:
	mkdir -p build/linux-amd64
	docker run --rm --network none --platform linux/amd64 \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/linux-amd64:/src/build/linux-amd64" \
		-w /src --entrypoint make $(IMAGE) -j2 all

all: $(PROGRAMS) $(BUILD_DIR)/libsunet.a

$(PROGRAMS): $(BUILD_DIR)/%: %.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. -pthread -MMD -MP -MF "$@.d" -MT "$@" "$<" $(LDFLAGS) $(LDLIBS) -o "$@"

$(NET_OBJECTS): $(BUILD_DIR)/%.o: %.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. -pthread -MMD -MP -c "$<" -o "$@"

$(BUILD_DIR)/libsunet.a: $(NET_OBJECTS)
	$(AR) rcs "$@" $^

-include $(addsuffix .d,$(PROGRAMS)) $(NET_OBJECTS:.o=.d)
