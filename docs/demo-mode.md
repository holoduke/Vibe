# Demo mode

Open **Settings ? Demo mode**, then choose a film. Esc ends playback and returns to the paused game. The film also ends automatically. The Windows menu starts the same executable in a separate offline process. The original window continues pumping events while its simulation and rendering wait. A demo reads the graphics settings on disk and does not save settings or terrain edits. Its log is `vibe-demo.log`.

On a cold start the shader cache may still be saving when the film ends. You can resume playing immediately. The next film is available when the previous process has closed.

The two processes keep separate graphics allocations. For a machine short of video memory, close the game and run a single film directly from the game directory. For example, run `./vibe.exe --demo drive`. In a developer checkout use `./build/vibe.exe --demo drive`.

| Argument | Film | What plays |
| --- | --- | --- |
| drive | Road movie | Ten drives, each filmed from five moving camera angles |
| rooms | Inside Vibe | Hotel and apartment, restaurants, hospital, houses, civic buildings, shops and launch complex |
| island | Island from above | River valley, mountain passes, buildings, coastline, harbor and airfield |
| launch | Last light | Dusk countdown, ground camera and tracking shot of the rocket |
| impact | Impact | Head-on collision and roof drop |
| action | In the action | First-person and third-person gameplay |
| flight | Cleared for takeoff | Runway, takeoff, bank and cockpit views |
| descent | From orbit | Continuous approach from 400 km to the castle lake |

## Editing a film

The menu, routes and car camera moves live in [showcase.h](../src/game/showcase.h). A route uses the road follower in `jeep.cpp`. Distances on a line use its own starting metre. Check the demo log for each vehicle and the position, speed and distance from its route every second.

[showcase_camera.h](../src/game/showcase_camera.h) holds the interior and aerial camera paths in world metres. Each row gives the start, end and focus point. The camera eases in and out before the next cut. The interior tour samples the buildings. It does not enumerate every room of every residential lot.

The launch, flight, action and impact sequences use the existing game simulation and capture controls. [main.cpp](../src/main.cpp) sets up the selected film before startup. Frame cues use a 60 Hz simulation step. Slow machines may take longer to play them. Run `./build/tests/vibe_tests.exe '[showcase]'` for the catalogue and camera checks.
