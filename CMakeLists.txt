cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(date_time_weather_app)

target_sources(app PRIVATE
	src/main.c
	src/external.c
	src/weather.c
	src/weather_icons.c
	src/gear_icon.c
	src/app_settings.c
	src/gui.c
)
