# Docker container env for Drone simulation (PX4 SITL)

## Prerequisites (must be installed before running)
- Docker with Compose 2.30.0 or newer (`docker compose version`) for `include` and `gpus: all`
- An x86_64 host — the Ground image uses the official x86_64 QGroundControl AppImage
- NVIDIA Container Toolkit — required to use the GPU inside Docker containers
  https://docs.nvidia.com/datacenter/cloud-native/container-toolkit/
- xterm — opens a terminal window on the Ubuntu GNOME or WSL2 host
- Git — downloads the cached external source code before Docker builds images
- Network access — needed to download the Ubuntu base image, package dependencies,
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

Run these commands from a graphical Ubuntu session. The GUI containers use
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

The Drone terminal opens a full-window shell in `/DroneSimEnv/drone_ws`
in the `main` tmux window. The background `communication` service runs
`MicroXRCEAgent udp4 -p 8888` for PX4 SITL. It also includes
`mavlink-routerd`, which stays idle during simulation.

Use another host terminal to view Agent logs or open a shell for inspection.

```bash
docker compose logs -f communication
# Press Ctrl+C to stop following the logs.
docker compose exec communication bash
ps -ef
exit
```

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

`sim_build.sh` builds the shared ROS 2 Jazzy image from
`tools/docker/Dockerfile.ros2_jazzy`, then builds all services registered in the root
`compose.yaml`. Each service owns its build context, mounts and terminal labels.
The three GUI services inherit Linux or WSLg settings from
`tools/runtime.yaml`. The run script selects WSLg automatically.

Keep the original terminal open. Closing an xterm detaches its tmux client.
Press any key or Ctrl+C in the original terminal to run
`docker compose down --remove-orphans`. This removes every project container,
including services without a window. Images and the Git cache remain available.

## Real aircraft on Jetson Orin Nano 8GB

Use a native ARM64 Jetson with Docker Engine, BuildKit, Compose 2.30+,
Git, Internet access and permission to use Docker. Check that Docker starts
at boot. Run from the repository root on the Jetson.

```bash
uname -m
docker info --format '{{.Architecture}}'
docker compose version
systemctl is-enabled docker
# If disabled, enable Docker at boot.
sudo systemctl enable docker
./tools/real_build.sh
./tools/real_run.sh
docker compose -f compose.real.yaml ps -a
docker compose -f compose.real.yaml logs --tail 50 communication
```

The first build compiles both services sequentially. Drone copies
`drone/drone_ws/src/` into its Ubuntu 24.04 image and builds against Jazzy
ros-base and px4_msgs release/1.16 at `392e831c1f659429ca83902e66820d7094591410`.
Neither build needs the simulation Git cache. Build only the changed service
while the old containers run, then apply the local images when ready.

```bash
./tools/real_build.sh drone
# For communication changes, build this target instead.
./tools/real_build.sh communication
# Apply changes and start all services, including manually stopped ones.
./tools/real_run.sh
```

SSH into the Jetson with a terminal. Drone waits in `sleep infinity`.
Bash loads ROS 2 and the installed workspace. Start control manually
in an isolated test environment with the flight controller disconnected.

```bash
docker compose -f compose.real.yaml exec drone bash
# Inside the container
ros2 pkg prefix drone_keyboard_control
ros2 launch drone_keyboard_control keyboard_control.launch.xml
```

Both services use host networking. Set `ROS_DOMAIN_ID` (default 0) and
`MAVLINK_PORT` (default 14550) consistently when starting the project.
Communication waits for UART devices. Both containers use `unless-stopped`
and recover after a reboot. A manual stop persists across reboots.
Docker restarts the container if it fails. Relaunch any interactive nodes
after leaving the shell or losing SSH.

```bash
docker compose -f compose.real.yaml stop drone
docker compose -f compose.real.yaml ps -a
docker compose -f compose.real.yaml start drone
```

The standalone commands below share the same `dronesimenv-real` project
and communication service. Use the integrated file for project management
once both services are installed. See the [Jetson verification checklist](docs/jetson-validation.md).

### Standalone communication on Jetson Orin Nano 8GB

Run these commands from the repository root on the ARM64 Jetson with Docker
Compose and BuildKit. The standalone build fetches Agent v2.4.3 directly and
defaults to two parallel compile jobs. The real project uses host networking
and a separate image tag. Stop the simulation before using the same host for hardware.

```bash
docker compose -f communication/compose.real.yaml build communication
docker compose -f communication/compose.real.yaml up -d --no-build communication
docker compose -f communication/compose.real.yaml logs -f communication
```

Configure persistent host udev aliases pointing to the appropriate ttyUSB or
ttyACM devices. The container reads host aliases under `/host-dev` so it can
detect devices added after startup. Both links use 921600 bps.

| Host alias | Pixhawk link | Receiver check |
| --- | --- | --- |
| `/dev/pixhawk_mavlink` | MAVLink Router | Check live heartbeat and telemetry at 100.73.40.80 and 100.71.165.38 on UDP 14550. |
| `/dev/pixhawk_dds` | Micro XRCE-DDS Agent (serial) | Check the Agent session and receive a VehicleStatus sample on a ROS 2 host with matching px4_msgs and DDS domain. |

To change both destinations' ports, prefix the `up` command with
`MAVLINK_PORT=14551`. Start with one adapter absent, connect it, then unplug
and reconnect each adapter separately. Check that the other process keeps its
PID and continues delivering data while only the affected link restarts.

```bash
ls -l /dev/pixhawk_mavlink /dev/pixhawk_dds
docker compose -f communication/compose.real.yaml top communication
# On the ROS 2 receiver, select the exact topic name reported by PX4.
ros2 topic list | grep vehicle_status
ros2 topic echo /fmu/out/vehicle_status_v1 --qos-reliability best_effort --once
# On the Jetson, stop the standalone project.
docker compose -f communication/compose.real.yaml down
```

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

All services use Ubuntu 24.04. The three GUI services also use ROS 2 Jazzy.

```
simulation
├─PX4 v1.16.2
├─Gazebo Harmonic
├─ROS-Gazebo bridge

ground
├─QGroundControl v5.1.5 (official x86_64 AppImage)

drone
├─px4_msgs release/1.16
├─RViz2

communication
├─Micro XRCE DDS Agent v2.4.3
└─MAVLink Router v4
```

## Image architecture

`sim_build.sh` builds the images in this order.

```text
ubuntu:24.04
├─ dronesimenv/ros2_jazzy:ubuntu24.04
│  ├─ dronesimenv/drone:ubuntu24.04
│  ├─ dronesimenv/simulation:ubuntu24.04
│  └─ dronesimenv/ground:ubuntu24.04
└─ dronesimenv/communication:ubuntu24.04
```

## NVIDIA graphics

The three GUI services request GPU access through the NVIDIA Container Toolkit.
While the simulation is running on Ubuntu, run `nvidia-smi` on the host.
Match graphics process IDs against `docker top simulation`, `docker top drone`
and `docker top ground` to check Gazebo, RViz2 and QGroundControl individually.
