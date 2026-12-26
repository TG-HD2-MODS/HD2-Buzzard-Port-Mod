cmake_minimum_required(VERSION 3.25)
project(buzzard_port C)
# HELLFORGE_SDK_DIR: the SDK folder of a HellForge checkout or installation (app/sdk/include).
include(${HELLFORGE_SDK_DIR}/cmake/HellForgeMod.cmake)
hellforge_add_mod(buzzard_port src/main.c src/older.c src/panel.c src/antiair.c src/strikes.c src/arc.c src/bomber.c src/missiles.c src/rearm.c src/settings.c src/voice.c src/voicebank.c)
