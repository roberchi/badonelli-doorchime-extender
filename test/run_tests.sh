#!/bin/sh
# Builds and runs the detector test on every recording in data/samples/.
# Needs only a C++ compiler. Exit code is 0 when all recordings give the expected result.
set -e
cd "$(dirname "$0")/.."
g++ -O2 -std=c++17 -Wall -o /tmp/intercom_detector_test test/detector_test.cpp
/tmp/intercom_detector_test data/samples/*.wav
