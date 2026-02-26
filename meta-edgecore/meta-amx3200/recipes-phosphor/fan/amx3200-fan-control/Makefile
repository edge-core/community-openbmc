obj_ec = ec-fan-ctrl.o
target_ec = ec-fan-ctrld

INC = include/

CXXPLAGS= -g -pthread -std=c++20 -DHAVE_CONFIG_H -I.
LDLLAGS= -g -lsystemd -lphosphor_dbus -lsdbusplus -lsystemd -lphosphor_logging -lsdbusplus -lsystemd -lphosphor_dbus -lsdeventplus -lstdc++fs
LDLIBS= -lm -ldl

all: target_ec

target_ec: $(obj_ec)
	${CXX} ${LDLLAGS} -o $(target_ec) $(obj_ec) ${LDLIBS}

%.o:%.cpp
	${CXX} ${CXXPLAGS} -c $< -o $@ -I ${INC}

.PHONY: clean
clean:
	rm -rf $(obj_ec) $(target_ec)
