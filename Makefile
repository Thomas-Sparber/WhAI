#CXX=clang++
CXX=g++

CXXFLAGS_COMMON=-std=c++17 -Wall -Wextra -Weffc++ -Wno-psabi -g -O3 -march=native -I./include -I./libs/tinyhtmlpp -fopenmp
CXXFLAGS_CLANG=-fsanitize=address -fno-omit-frame-pointer
CXXFLAGS_GCC=
#CXXFLAGS=$(CXXFLAGS_COMMON) $(CXXFLAGS_CLANG)
CXXFLAGS=$(CXXFLAGS_COMMON) $(CXXFLAGS_GCC)

LDFLAGS_COMMON=-pthread -lcurl -fopenmp
LDFLAGS_CLANG=-fsanitize=address
LDFLAGS_GCC=
#LDFLAGS=$(LDFLAGS_COMMON) $(LDFLAGS_CLANG)
LDFLAGS=$(LDFLAGS_COMMON) $(LDFLAGS_GCC)

SOURCES=\
	src/crawler.cpp

MAIN=\
	src/whai.cpp

ALL_SOURCES=$(SOURCES) $(MAIN)

#Main targets
MAIN_TARGET=whai
TEST_TARGETS=\
	test_tokenizer \
	test_referencefrequency \
	test_create \
	test_findcontent \
	test_mergecandidates \
	test_compare \
	test_save \
	test_generate \
	test_gen_no_context \
	test_wanted \
	test_inspect_nextwords \
	test_level_distribution \
	test_crawler_sample \
	test_crawler_content \
	test_crawler_whitelist \
	test_crawler \
	test_brain_statistics \
	test_nextwordpredictor \
	test_vectorspace \
	test_generator \
	test_topicmodel \
	test_retrieval \
	test_dream_determinism \
	test_dream_options \
	test_site_profile \
	test_syntactic_tokens \
	test_search_service

all: $(MAIN_TARGET)

eval_nextword: $(OBJECTS) bin/eval_nextword.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_explain: $(OBJECTS) bin/eval_explain.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

demo_brainlevels: $(OBJECTS) bin/demo_brainlevels.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_senses: $(OBJECTS) bin/eval_senses.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

whai_search: $(OBJECTS) bin/whai_search.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

diag_routing: $(OBJECTS) bin/diag_routing.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

diag_wordvec: $(OBJECTS) bin/diag_wordvec.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_contrast: $(OBJECTS) bin/eval_contrast.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_efficiency: $(OBJECTS) bin/eval_efficiency.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_concept_retrieval: $(OBJECTS) bin/eval_concept_retrieval.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_clusters: $(OBJECTS) bin/eval_clusters.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_retrieval: $(OBJECTS) bin/eval_retrieval.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_generation: $(OBJECTS) bin/eval_generation.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)
tests: $(TEST_TARGETS) $(MCP_TEST_TARGETS)

# MCP server (mcp/): protocol layer and JSON without WhAI code; whai_mcp and test_whai_mcp add the WhAI tools
MCP_TEST_TARGETS=test_mcp_json test_mcp_server test_whai_mcp
MCP_CXXFLAGS=$(CXXFLAGS) -I./mcp

bin/mcp/%.cpp.o: mcp/%.cpp
	@mkdir -p bin/mcp
	@echo "Compiling $@"
	@$(CXX) -c -MD $(MCP_CXXFLAGS) -o $@ $<

-include $(wildcard bin/mcp/*.cpp.d)

test_mcp_json: bin/mcp/test_mcp_json.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)
	./$@

test_mcp_server: bin/mcp/test_mcp_server.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)
	./$@

test_whai_mcp: $(OBJECTS) bin/mcp/test_whai_mcp.cpp.o whai_mcp
	@echo "Linking $@"
	@$(CXX) $(OBJECTS) bin/mcp/test_whai_mcp.cpp.o -o $@ $(LDFLAGS)
	./$@

whai_mcp: $(OBJECTS) bin/mcp/whai_mcp.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

eval_gate: $(OBJECTS) bin/eval_gate.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

# compares its results with the whai_search binary
test_search_service: $(OBJECTS) bin/test_search_service.cpp.o whai_search
	@echo "Linking $@"
	@$(CXX) $(OBJECTS) bin/test_search_service.cpp.o -o $@ $(LDFLAGS)
	./$@

ALL_SOURCES = $(SOURCES) $(MAIN) $(wildcard $(TEST_DIR)/*.cpp)
OBJECTS=$(SOURCES:src/%.cpp=bin/%.cpp.o)
MAIN_OBJECT=$(MAIN:src/%.cpp=bin/%.cpp.o)
DEPS=$(wildcard bin/*.cpp.d)
-include $(DEPS)

whai: $(OBJECTS) $(MAIN_OBJECT)
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)

test_%: $(OBJECTS) bin/test_%.cpp.o
	@echo "Linking $@"
	@$(CXX) $^ -o $@ $(LDFLAGS)
	./$@

bin/%.cpp.o: src/%.cpp
	@echo "Compiling $@"
	@$(CXX) -c -MD $(CXXFLAGS) -o $@ $<

clean:
	@echo "Cleaning"
	@rm -f \
		bin/*.o \
		bin/*.d \
		bin/mcp/*.o \
		bin/mcp/*.d \
		whai_mcp eval_gate $(MCP_TEST_TARGETS) \
		$(MAIN_TARGET) eval_nextword eval_generation eval_retrieval eval_clusters eval_concept_retrieval eval_efficiency eval_explain demo_brainlevels eval_senses whai_search diag_routing diag_wordvec eval_contrast \
		$(MAIN_TARGET:%=%.exe) \
		$(TEST_TARGETS) \
		$(TEST_TARGETS:%=%.exe)

.PHONY: all clean gcc tests
