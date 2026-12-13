FQBN ?= esp32:esp32:lilygo_t_display_s3
PORT ?= /dev/cu.usbmodem114101
BAUD ?= 115200

.PHONY: compile upload flash monitor clean

compile:
	arduino-cli compile --fqbn $(FQBN) .

upload:
	arduino-cli upload -p $(PORT) --fqbn $(FQBN) .

flash:
	arduino-cli compile --upload -p $(PORT) --fqbn $(FQBN) .

monitor:
	arduino-cli monitor -p $(PORT) -c baudrate=$(BAUD)

clean:
	rm -rf build
