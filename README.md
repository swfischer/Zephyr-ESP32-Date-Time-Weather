# Zephyr-ESP32-Date-Time-Weather

This is a Zephyr RTOS based Date/Time/Weather Application for ThingPulse ESP32 Wifi Color Display Kit Grande.

See https://thingpulse.com/product/esp32-wifi-color-display-kit-grande/ for details of this kit.

# Purpose

I purchased a ThingPulse ESP32 Wifi Color Display Kit Grande kit and got it assembled and working with the weather application that ThingPulse provides, but I had a lot of trouble with the PlatformIO tool, so I wanted to switch to some other code platform.  

# OS and application features

I choose to use Zephyr RTOS since I've had some experience with it in the past and it appeared to have all of the drivers needed to support this kit.

I used AI to help port the ThingPulse application to Zephyr RTOS.

Instead of adding a file system to access the icon files, I converted them to "C" structures and compiled them directly into the application.

A settings feature was added to allow selection of the time format and units for some weather data.  Also, added the ability to support multiple locations that are selectable via the settings feature.

The project enables the 8MB of PSRAM on the ESP32 module and uses it to off load some of the graphics RAM needed.

# Installing Zephyr and Compiling the Project

* Refer to this website for details on installing Zephyr:

https://docs.zephyrproject.org/latest/develop/getting_started/index.html

I used a WSL Ubuntu environment.

* The application code can be downloaded via:

cd <app-directory>
git clone https://github.com/swfischer/Zephyr-ESP32-Date-Time-Weather.git .

* Update the "src/settings.h" file

The "src/settings.h" file has several items that must be filled in before the application will function properly.  Open this file in an editor, search for "fill-in", and fill in the appropriate data.

Refer to https://docs.thingpulse.com/how-tos/openweathermap-key/ regarding the open weather map key.

* Configure west:

source <zephyrproject-location>/zephyrproject/.venv/bin/activate

* Compile the project from within the downloaded application code directory:

cd <app-directory>
west build -p always -b esp32_devkitc/esp32/procpu .

* Flash the project to a connected board:

west flash
