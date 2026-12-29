# Docker container env for Drone simulation (PX4 SITL)

## Prerequisites (must be installed before running)
- Docker with Compose 2.30.0 or newer (`docker compose version`) for `include` and `gpus: all`
- An x86_64 host — the Ground image uses the official x86_64 QGroundControl AppImage
- NVIDIA Container Toolkit — required to use the GPU inside Docker containers
  https://docs.nvidia.com/datacenter/cloud-native/container-toolkit/
- xterm — opens a terminal window on the Ubuntu GNOME or WSL2 host
- Git — downloads the cached external source code before Docker builds images
- Network access — needed to download the CUDA base image, package dependencies,
  QGroundControl and any missing external Git sources

Install xterm before running the project:

```bash
sudo apt-get update
sudo apt-get install -y xterm
```

## Demo Video

[![Watch the demo](https://img.youtube.com/vi/C68um9y9g6o/0.jpg)](https://www.youtube.com/watch?v=C68um9y9g6o)

## How to use
### clone the repository
```bash
git clone https://github.com/chan1945/DroneSimEnv.git
```
### Build images and run containers

Run these commands from a graphical Ubuntu session. The containers use
Ubuntu 24.04 and ROS 2 Jazzy. `sim_run.sh` also detects WSL2 and applies its
WSLg settings automatically.

```bash
cd DroneSimEnv
./tools/sim_build.sh
./tools/sim_run.sh
```

Run `./tools/sim_build.sh` on the first checkout and after changing Dockerfiles
or build dependencies. The run script uses `docker compose up -d --no-build`
and recreates the project containers. Run `docker compose ps` in another
terminal from the repository root to see their status.

`simulation/simulation.yml` selects the PX4 model and Gazebo world. The default
configuration uses the built-in `x500_depth` model and `walls` world. Edit this YAML
and restart `sim_run.sh` to change them without rebuilding the image. See
[Simulation settings](docs/simulation-settings.md) for configuration and logs.
Run `sim_run.sh` without arguments, or use `--help` to show usage information.

### Fly with the keyboard

After building the images and starting the simulation, run this command in the
**Drone** terminal's shell:

```bash
ros2 launch drone_keyboard_control keyboard_control.launch.xml
```

Fly in the same **Drone** xterm and tmux pane on Ubuntu or WSL2 with WSLg.
Release all movement keys, press **P**, and wait for the arm confirmation in
the terminal. Hold **Shift** to take off, then release it at the desired height.

| Keys | While held |
| --- | --- |
| **W / S** | Move forward / backward relative to the nose |
| **A / D** | Move left / right relative to the nose |
| **Shift / Ctrl** | Climb / descend |
| **Q / E** | Turn left / right at 45°/s |

Hold keys together to combine movement and turns. The combined movement target
is 2 m/s. Releasing both keys for an axis immediately zeros that axis's command.
Leaving the xterm or switching to another tmux pane neutralizes all controls so
the drone can brake and hover. After returning, release and press the keys again.
`Ctrl+C` stops the launch. See the [package design](docs/keyboard-rc-design.md).

### Simulation terminals

The simulation container starts tmuxinator from this YAML and runs PX4 SITL
and Gazebo in its `px4` tmux window. Use `Ctrl+B`, then `0` to switch to the
simulation shell, and `Ctrl+B`, then `1` to return to PX4.

The Drone terminal uses `drone/drone.yml` to create a tmux window with two
side-by-side panes. The left pane automatically runs `MicroXRCEAgent udp4 -p 8888`
and displays its logs. The right pane opens a shell in `/DroneSimEnv/drone_ws`
and is selected initially. The port matches PX4 SITL's default DDS client port.

Press `Ctrl+B`, then an arrow key to move between panes. Press `Ctrl+B`, then
`Z` to zoom the selected pane or restore the split layout. If the Agent exits,
its pane remains available as a shell so you can inspect its output and restart
it. Reconnecting to the existing `drone` session does not start another Agent.

RViz2 opens automatically from the Drone container when a GUI display is
available. Its output appears in a separate `rviz` tmux window; press `Ctrl+B`,
then `1` in the Drone terminal to view it. See [RViz2](docs/rviz.md) for startup,
logs and visualization setup.

The Simulation container also runs the [ROS-Gazebo bridge](docs/ros-gz-bridge.md)
to publish the simulation clock and depth camera data as ROS 2 topics. Drone
nodes and RViz2 receive those topics through the shared ROS domain.

The build script first prepares external Git sources in `tools/_git_clones`.
It clones PX4 v1.16.2 with its submodules, px4_msgs `release/1.16`, and
Micro-XRCE-DDS-Agent v2.4.3. Later builds reuse valid cached copies and only
download a requested ref when that cache does not have it. Do not edit files in
this folder; the script stops rather than overwriting unexpected changes.

Compose builds the shared CUDA and ROS 2 images from
`tools/docker/compose.yaml`, then builds all services registered in the root
`compose.yaml`. Each service owns its build context, mounts and terminal labels.
The three GUI services inherit Linux or WSLg settings from
`tools/docker/runtime.yaml`. The run script selects WSLg automatically.

Keep the original terminal open. Closing an xterm detaches its tmux client.
Press any key or Ctrl+C in the original terminal to run
`docker compose down --remove-orphans`. This removes every project container,
including services without a window. Images and the Git cache remain available.

### Add a service

Create a directory such as `worker/` with its own Dockerfile and
`worker/compose.yaml`. Fetch any new external sources in the Dockerfile or
Compose build configuration. Paths in the included file are relative to its
directory.

```yaml
# Build the worker from its own directory and run it in the background.
services:
  worker:
    build: .
```

Append `  - ./worker/compose.yaml` to the root `include` list. Check registration
with `docker compose config --services`, then run `./tools/sim_build.sh` and
`./tools/sim_run.sh`. Use `docker compose exec worker sh` to open a shell
if the image includes one.

Omit the `dronesimenv.terminal` label or set it to `"false"` for background
services. For an interactive service with tmux installed, set these labels
under the service definition. The session name follows the service name.

```yaml
# Open an xterm and attach to the worker tmux session.
labels:
  dronesimenv.terminal: "true"
  dronesimenv.title: "Worker"
  dronesimenv.workdir: /work
```

### Reconnect to a tmux session

While `sim_run.sh` is still waiting for a key press, reopen a service terminal
with this command in another host terminal:

```bash
docker compose exec drone tmux new-session -A -s drone -c /DroneSimEnv/drone_ws
```

Replace `drone` with `simulation` or `ground` when needed. Their starting
folders are `/DroneSimEnv/simulation_ws` and `/DroneSimEnv/ground_ws`.

To fly from a reopened Drone terminal, reconnect through xterm so the package
can identify its window. If a previous keyboard launch is still running, stop it
with `Ctrl+C` and start it again in the reopened pane.

```bash
xterm -bg black -fg white -T 'Drone (ROS 2)' -e bash -c \
  'exec docker compose exec --env "WINDOWID=${WINDOWID:?}" drone tmux new-session -A -s drone -c /DroneSimEnv/drone_ws'
```

### QGroundControl logs

QGroundControl output appears in the `qgc` tmux window. Use this command to
read its recent output when QGroundControl does not open or closes unexpectedly:

```bash
docker compose exec -T ground tmux capture-pane -p -S -200 -t ground:qgc
```

### QGroundControl settings

See [QGroundControl settings](docs/qgc-settings.md) for default INI configuration
and how settings are reset between runs.

## Included Software

The three simulation services share Ubuntu 24.04, CUDA 13.5.0 and ROS 2 Jazzy.

```
simulation
├─PX4 v1.16.2
├─Gazebo Harmonic
├─ROS-Gazebo bridge

ground
├─QGroundControl v5.1.5 (official x86_64 AppImage)

drone
├─px4_msgs release/1.16
├─Micro XRCE DDS Agent v2.4.3
├─RViz2
```

## Image architecture

`sim_build.sh` builds the images in this order.

```text
nvcr.io/nvidia/cuda:13.5.0-devel-ubuntu24.04
└─ dronesimenv/base_amd64:cuda13.5.0
   └─ dronesimenv/ros2_jazzy:cuda13.5.0-jazzy
      ├─ dronesimenv/drone:cuda13.5.0
      ├─ dronesimenv/simulation:cuda13.5.0
      └─ dronesimenv/ground:cuda13.5.0
```

## CUDA requirement

The host NVIDIA driver and NVIDIA Container Toolkit must support the CUDA 13.5.0
image. After building the images, verify GPU access with the following command.

```bash
docker run --rm --gpus all dronesimenv/base_amd64:cuda13.5.0 nvidia-smi
```
