# Demo mode

Press **Esc** and choose **DEMO** under **FREE ROAM**. The gallery shows all eight films in two rows of four. Click a preview to play, or move with the arrow keys, WASD, the D-pad or the left stick and press Enter or A. The selected film has an amber frame and a short description below the grid.

Press **Esc** during a film to return to the same selection. You also return there when the film ends. Choose **BACK** or press Esc or B in the gallery to return to the main menu.

Road movie runs ten 20-second drives. Each drive starts at speed with the doors shut. The camera moves within a shot and cuts directly to the next angle every four seconds. Cars follow the road at a speed planned for each bend, with countersteered slides on the dirt circuit. Road movie uses the road geometry directly so each shot starts on the surface even while nearby physics is loading. Impact and regular gameplay still use live vehicle physics. The sports car has a longer stretch of highway.

On Windows the selected film runs in a separate offline process. The original window continues pumping events while its simulation and rendering wait. A demo reads the graphics settings on disk and does not save settings or terrain edits. Its log is `vibe-demo.log`.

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

## Gallery previews

The eight stills are packed in `assets/hud/demo_previews.jpg` in reel ID order. Each cell measures 512 × 288 pixels. The gallery decodes the sheet on first use and converts it for the current display mode. `VIBE_TEST_MENU=demo:6` selects the seventh preview for a capture. Add `VIBE_TEST_DEMO=flight` to exercise playback and return.

## Editing a film

The menu, routes and car camera moves live in [showcase.h](../src/game/showcase.h). A route uses the road follower in `jeep.cpp`. Distances on a line use its own starting metre. Check the demo log for each vehicle and the position, speed and distance from its route every second.

[showcase_camera.h](../src/game/showcase_camera.h) holds the interior and aerial camera paths in world metres. Each row gives the start, end and focus point. The camera eases in and out before the next cut. The interior tour samples the buildings. It does not enumerate every room of every residential lot.

The launch, flight, action and impact sequences use the existing game simulation and capture controls. [main.cpp](../src/main.cpp) sets up the selected film before startup. Frame cues use a 60 Hz simulation step. Slow machines may take longer to play them. Run `./build/tests/vibe_tests.exe '[showcase]'` for the catalogue and camera checks.
