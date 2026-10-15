# Environment for Windows (Git Bash). Usage:  source tools/env.sh
# The same tools as F:\VectrexDeepSeaHorror\tools\env.sh; adjust if they live elsewhere.
ARM_ROOT="C:/PROGRA~2/ARMGNU~1/12977F~1.2MP"   # Arm GNU Toolchain (8.3 short path because of the spaces)
export UVM2_ARM_TOOLCHAIN="$ARM_ROOT"
export PATH="/c/PROGRA~2/ARMGNU~1/12977F~1.2MP/bin:/c/Users/ocare/AppData/Local/Microsoft/WinGet/Links:/c/Users/ocare/AppData/Local/Programs/Python/Python312:/c/Program Files/CMake/bin:/c/msys64/mingw64/bin:/c/Users/ocare/.cargo/bin:$PATH"
export CMAKE_GENERATOR=Ninja
