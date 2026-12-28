CPPFLAGS := -Isrc
CXXFLAGS := -std=c++20 -O3 -march=x86-64-v3 -ffp-contract=off -fno-math-errno -fopenmp -Wall -Wextra
LDLIBS := -lembree4 -fopenmp
SOURCES := $(wildcard src/*.cpp src/*/*.cpp)
OBJECTS := $(patsubst src/%.cpp,build/%.o,$(SOURCES))

build/cinema: $(OBJECTS)
	$(CXX) $(OBJECTS) $(LDLIBS) -o $@

build/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/check: tests/scene.cpp $(filter-out build/main.o,$(OBJECTS))
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDLIBS) -o $@

-include $(OBJECTS:.o=.d)
