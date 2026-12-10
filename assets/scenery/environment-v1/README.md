# Rolling horizon, road and sky

The **Rolling Horizon** setting in **Sprite Replacements** selects these
512×256 textures. Gemini Hydrogen authored the grayscale materials through
Antigravity. ImageGen supplied the transparent distant-cloud artwork.

- `horizon.png` shades all 32 native horizon cels in the displayed strip's
  coordinates.
- `road.png` tiles across and into the road or ground fill. The presentation
  scrolls it with the board frame and shifts it with the camera.
- `sky.png` adds a gradual atmospheric gradient to the sky fill.
- `distant-clouds.png` adds a soft cloud bank above the observed sky-side
  edge of the horizon strip.

The grayscale maps supply signed brightness around neutral gray. The live
arcade palette supplies color and controls how brightly the clouds appear.
Road and sky art is applied to the stock flight background.
Custom stages with a keyed sky keep their authored backdrop.
