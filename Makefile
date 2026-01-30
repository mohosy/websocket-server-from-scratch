CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -pthread

SRCS = src/protocol/frame.cpp src/protocol/handshake.cpp \
       src/server/connection.cpp src/server/server.cpp \
       src/app/chat.cpp src/main.cpp

OBJS = $(SRCS:.cpp=.o)
TARGET = websocket-server

TEST_SRCS = src/protocol/frame.cpp src/protocol/handshake.cpp tests/test_protocol.cpp
TEST_TARGET = test_protocol

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(TEST_SRCS)
	$(CXX) $(CXXFLAGS) -o $@ $^

demo: $(TARGET)
	./$(TARGET) --demo

clean:
	rm -f $(OBJS) $(TARGET) $(TEST_TARGET)

.PHONY: all test demo clean
