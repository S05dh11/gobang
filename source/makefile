.PHONY:clean
all: gobang

gobang: gobang.cpp server.hpp logger.hpp online.hpp db.hpp util.hpp room.hpp matcher.hpp session.hpp
	g++ -std=c++11 $^ -o $@ -lmysqlclient -ljsoncpp -lpthread -lboost_system

clean:
	rm -f gobang