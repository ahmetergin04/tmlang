# tmlang

A programming language for describing **Turing machines**, with an interpreter and a debugger.

## The language at a glance
|Declaration | What it defines |
|---|---|
| `alphabet` | The tape symbols a machine may use |
| `state_set` | A set of states; sets can be combined with `\/` (union) and `\` (difference) |
| `transition_func` | The transition rules |
| `tm` | A machine: states, alphabet, start state, transition function, halting states |
| `tape` | The initial tape contents |
| `ctm` | A composite machine |
| `run` | Runs a machine on a tape |


## Building

 **CMake 3.16 or newer** and a **C++20 compiler**.

The debugger GUI uses **GLFW 3.4**, **OpenGL** and **Dear ImGui 1.92.9b**. CMake downloads GLFW and
ImGui on the first configure (into `build/_deps`, internet needed once) and compiles them into the
`tmlang` executable. OpenGL comes from the system.

### Linux

GLFW needs the X11 and OpenGL development headers:

```sh
# Debian / Ubuntu
sudo apt install build-essential cmake libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev

# Fedora
sudo dnf install gcc-c++ cmake libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel mesa-libGL-devel

# Arch
sudo pacman -S base-devel cmake libx11 libxrandr libxinerama libxcursor libxi mesa
```

The build is X11 only and runs on Wayland desktops through XWayland. For native Wayland set
`GLFW_BUILD_WAYLAND` to `ON` in `CMakeLists.txt` and also install `libwayland-dev libxkbcommon-dev`
(or your distribution's equivalents).

```sh
./build.sh 
```

### Windows

Nothing extra to install: OpenGL ships with Windows. Use `build.bat`. 

## Usage

```sh
tmlang [-printMachineTrace] [-printTransitionTrace] [script]
```

### Flags

| Flag | Effect |
|---|---|
| `-printMachineTrace` | After each `run`, prints a tree of every TM/CTM call: how each call ended, how many steps it took, and the tape after it returned. Built-in `R`/`L` and writes are not calls, so they are not shown. |

Example (`tests/test_ctm.tm`):

```
run(reset_nines, t_nums): halt after 20 steps
~ [#] "2" "1" "1"
`-- reset_nines (ctm): halt after 20 steps  |  ~ [#] "2" "1" "1"
    `-- bump_all (ctm): halt_yes after 10 steps  |  ~ # "2" "9" "9" [#]
        |-- Bump (tm): halt after 1 steps  |  ~ # ["2"] "9" "3"
        `-- Bump (tm): halt after 1 steps  |  ~ # "2" "9" ["9"]
```

`-printTransitionTrace` prints the same tree, plus one line per step under the call that made it, with the tape after that step. TM steps are written like transitions in the language; CTM steps are `R`, `L`, `write <symbol>` and `goto <label>: row <condition>` (the row that was picked). It includes everything `-printMachineTrace` shows. A run that hits the step limit prints 10000 step lines.

```
`-- go (ctm): halt after 3 steps  |  ~ [#]
    |-- L  |  [~]
    `-- M (tm): halt after 2 steps  |  ~ [#]
        |-- ("s", ~) |-- ("s", ~, ->)  [default ~ rule]  |  ~ [#]
        `-- ("s", #) |-- (halt, #, <>)  |  ~ [#]
```
