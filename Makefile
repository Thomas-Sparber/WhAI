CXX=g++

CXXFLAGS=-c -std=c++17 -Wall -Wextra -Weffc++ -Wno-psabi -I./include
CXXFLAGS_DEBUG=-g -O0 -funwind-tables
CXXFLAGS_RELEASE=-O3 -DNDEBUG

LDFLAGS=-pthread
LDFLAGS_DEBUG=
LDFLAGS_RELEASE=

SOURCES=\
	src/ai.cpp

#Main targets
all: ai_debug ai_release

OBJECTS_DEBUG=$(SOURCES:src/%.cpp=bin/%.cpp.debug.o)
OBJECTS_RELEASE=$(SOURCES:src/%.cpp=bin/%.cpp.release.o)
DEPS=$(OBJECTS:%=bin/%.cpp.debug.d)
-include $(DEPS)

ai_debug: $(OBJECTS_DEBUG)
	@echo "Linking $@"
	@$(CXX) $< -o $@ $(LDFLAGS) $(LDFLAGS_DEBUG) $($@_FLAGS)

ai_release: $(OBJECTS_RELEASE)
	@echo "Linking $@"
	@$(CXX) $< -o $@ $(LDFLAGS) $(LDFLAGS_RELEASE) $($@_FLAGS)

bin/%.cpp.debug.o: src/%.cpp
	@echo "Compiling $@"
	@$(CXX) -MD $(CXXFLAGS) $(CXXFLAGS_DEBUG) -o $@ $<

bin/%.cpp.release.o: src/%.cpp
	@echo "Compiling $@"
	@$(CXX) -MD $(CXXFLAGS) $(CXXFLAGS_RELEASE) -o $@ $<

clean:
	rm -f \
		bin/*.o \
		bin/*.d \
		$(all)

.PHONY: all debug release clean
