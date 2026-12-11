OBJECTS= \
    threadpool.o \
    queue.o \
    buffer.o \
    audiofiledecoder.o \
    bgpoint.o \
    debug.o \
    driver.o \
    effect.o \
    player.o \
    fir.o \
    componentmanager.o \
    component.o \
    eq.o \
    Biquad.o \
    util/mutil.o \
    util/sharedmem.o \
    alsa.o \
    pulse.o \
    notify.o \
    notifier_impl.o \
    vumeter.o \
    jbufferout.o \
    metadata.o \
    common.o 
PY_OBJECTS= \
    py_exposer.o

CC=gcc
CXX=g++
INCLUDE= -I/usr/include/python3.9 -I/usr/include/x86_64-linux-gnu/python3.9
CFLAGS= -g -O2 -fPIC  $(INCLUDE) -DDEBUG
CXXFLAGS= -g -O2 -fPIC -std=c++17 $(INCLUDE) -DDEBUG
LDFLAGS= -shared -lao -lasound -lboost_python39 -lboost_numpy39 -lm -lpthread -lpulse-simple
LIBNAME_PY = vrok.so

$(LIBNAME_PY): $(OBJECTS)  $(PY_OBJECTS)
	$(CXX) $(OBJECTS) $(PY_OBJECTS)  -o $@  $(LDFLAGS)
	
all: $(EXECUTABLE)

clean:
	rm *.o 
	rm vrok.so

audiofiledecoder.o: audiofiledecoder.h thirdparty/dr_libs/dr_mp3.h thirdparty/dr_libs/dr_wav.h thirdparty/dr_libs/dr_flac.h
