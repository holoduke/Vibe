The loading screen's art (2026-12-26): assets/loader/pictures/*.jpg - real pictures of the game, one at a time over the whole
window - and assets/loader/splash_logo.png, the wordmark (scaled from tools/splash/src/title.png).

A new picture:   bash tools/splash/pictures.sh <build> <hour> <name> "<x,y,z,yaw,pitch/...>"     (its head says the rest)
How it looks:    VIBE_LOADER_SHOT=build/trshot/x.ppm VIBE_LOADER_LINGER=6 VIBE_LOADER_SEED=3 through the run lock;
                 VIBE_LOG_LOADER=1 names each picture as it comes on.

Until 2026-12-26 it was four drawn comic panels with moving clips (make_splash.py, capture.sh, splash_clips.bin: in git's history).
