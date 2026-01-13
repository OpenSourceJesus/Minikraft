#!/bin/bash
# Wrapper script to run benchmark with the correct Python

# Try to find a Python with matplotlib
if /usr/bin/python3 -c "import matplotlib; import numpy" 2>/dev/null; then
    exec sudo /usr/bin/python3 "$(dirname "$0")/benchmark_packets.py" "$@"
elif python3 -c "import matplotlib; import numpy" 2>/dev/null; then
    exec sudo python3 "$(dirname "$0")/benchmark_packets.py" "$@"
else
    echo "ERROR: matplotlib/numpy not found in any Python installation"
    echo "Please install: sudo apt-get install python3-matplotlib python3-numpy"
    echo "Or: pip3 install matplotlib numpy --user"
    exit 1
fi
