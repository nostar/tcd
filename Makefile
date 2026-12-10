#Copyright (C) 2021 by Thomas A. Early, N7TAE

include tcd.mk
CC  = gcc
CXX = g++

ifeq ($(debug), true)
CXXFLAGS = -ggdb3 -W -Werror -Icodec2 -MMD -MD -std=c++17
else
CXXFLAGS = -W -Werror -Icodec2 -MMD -MD -std=c++17
endif

LDFLAGS = -pthread

SRCS = $(wildcard *.cpp) $(wildcard codec2/*.cpp) $(wildcard mbe/*.cpp) $(wildcard mbe/imbe/*.cpp) $(wildcard mbe/ambe2/*.cpp)
CSRCS = $(wildcard mbe/ambe/*.c)
OBJS = $(SRCS:.cpp=.o) $(CSRCS:.c=.o)
DEPS = $(SRCS:.cpp=.d) $(CSRCS:.c=.d)
EXE = tcd

$(EXE) : $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@

%.o : %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

%.o : %.c
	$(CC) -c $< -o $@

clean :
	$(RM) $(EXE) $(OBJS) $(DEPS)

-include $(DEPS)

# The install and uninstall targets need to be run by root
install : $(EXE)
	cp $(EXE) $(BINDIR)
	cp $(EXE).service /etc/systemd/system/
	systemctl enable $(EXE)
	systemctl daemon-reload
	systemctl start $(EXE)

uninstall :
	systemctl stop $(EXE)
	systemctl disable $(EXE)
	systemctl daemon-reload
	rm -f /etc/systemd/system/$(EXE).service
	rm -f $(BINDIR)/$(EXE)
	systemctl daemon-reload
