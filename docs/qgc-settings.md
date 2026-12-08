# QGroundControl settings

`ground/QGroundControl.ini` provides the default QGC 5.1.5 settings, including
UDP auto-connect on MAVLink port 14550. `sim_run.sh` mounts this default file
read-only. Before starting QGC, `ground/ground.yml.erb` copies it to
`/home/qgcuser/.config/QGroundControl/QGroundControl.ini`, replacing any existing
user INI on each startup. The copy and QGC both run as `qgcuser`.

The default INI sets `firstRunPromptIdsShown="3"` to skip the combined initial
setup prompt in QGC 5.1.5. Units and the offline vehicle defaults come from the
INI. Remove this entry to show the prompt on the next simulation run.

Settings changed in QGC are stored only inside the running container. Stopping
`sim_run.sh` removes the containers and their user settings. The next run starts
from the repository defaults again. Reconnecting to an existing tmux session
keeps the running QGC and does not copy the INI again.

Edit `ground/QGroundControl.ini` to change the defaults for the next run. INI
changes take effect the next time `./tools/sim_run.sh` starts the containers.
Use `./tools/sim_build.sh` to install the official v5.1.5 x86_64 AppImage in
the Ground image. The build verifies its published SHA-256 before extracting
it. [QGroundControl v5.1.5 release](https://github.com/mavlink/qgroundcontrol/releases/tag/v5.1.5)

Docker volumes from the previous settings implementation are no longer used
and are not automatically deleted.
