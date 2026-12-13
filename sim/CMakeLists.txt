# PC simulator of plakoro-hp (PLAKORO HP). Use tools\sim.ps1.
cmake_minimum_required(VERSION 3.16)
project(plakoro_sim C)
set(SIM_EXE plakoro_sim)
set(SIM_SLOT SIM_SLOT_PLAKORO)
set(SIM_HW_FILES main.c sd_assets.c screen_stream.c)
include(sim_common.cmake)
