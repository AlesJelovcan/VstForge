# 3D kit model

The first `.obj` file here is built into PercForge as its 3D kit (the **3D** button on the kit panel).
Without one, the 3D view asks for a file (right-click the 3D kit: **Load 3D kit model**); your choice is remembered.

Make one in Blender: File > Export > Wavefront (.obj), with normals. Name the parts so PercForge knows what they are:
`Kick`, `Snare`, `Tom1`, `Tom2`, `Tom3` (higher numbers = lower toms; Tom3 = floor tom), `HiHat` (top) and
`HiHatBottom`, `Crash1` (drummer's left), `Crash2`, `Ride`, `China`, `Splash`. Anything with `Stand` in its name
stays still. Give drum heads a material whose name starts with `Skin`: those faces flex when the drum is hit.
