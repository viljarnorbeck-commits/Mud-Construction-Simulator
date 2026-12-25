# Wheel loader

The procedural loader uses the Volvo L120H size class as its dimensional reference,
with a long-lift assembly adapted to the existing haulers. It is an original mesh
and linkage, not a reproduction of Volvo's proprietary Torque Parallel mechanism.

Reference: [Volvo L120H product guide, dimensions and hydraulics](https://www.volvoce.com/-/media/volvoce/global/products/wheel-loaders/wheel-loaders/brochures/product_guide_l120h_t4f_en_22_20062971_b.pdf).
The guide specifies a 3.3 m wheelbase, about 20 tonnes, 3 m bucket width,
5.4 s lift and 2.1 s tilt cycle. The long-boom option adds 450 mm of lift.

`LoaderRig.h` is the common centimetre-scale geometry for the mesh, cutting edge,
bucket pivot and closed two-link bell crank. Raised chassis towers carry paired
3 m arms. The bucket retains its attitude while lifting, within mechanical pitch
limits. The ram anchor and bell crank move with the arms. Both hydraulic circuits
share available flow, ramp in/out and slow under payload; the existing controls
are retained. The 2.9 m bucket has a hollow welded shell, cheeks and a cutting lip.

Dump clearance at full lift and 45 degrees is about 3.02 m above the chassis
datum, against approximately 2.59 m truck and 2.38 m dumper rims. Approach a hauler
sideways with its bed lowered, lift fully, roll forward into dump, then reverse.
Ground slope, rut sinkage and vehicle roll affect actual clearance.

The loader samples 13 points across its cutting edge. Penetration, bucket pitch,
forward lip travel and free capacity limit each bite. Rolling back can finish a
bite while the wheels have stopped. Holding the lip still or filling the bucket
stops excavation. The excavator measures tooth travel into its mouth when the
stick pulls or the bucket curls. Lowering its boom alone does not collect soil.

Material leaves the moving lip in ballistic packets. Collision sweeps from the
previous bed frame to the current one and accounts for wall velocity. Received
material joins the per-material cargo, axle load, rendering and save data.
The tailgate opens as the bed rises. Discharge depends on the liner's pitch
relative to gravity, fill fraction, moisture and the mixture's properties.
If a shallow tilt leaves a residue, raise the bed further. Overflow and runoff
remain in the same packet ledger until they land. Small spray particles are
decorative. The falling-load save format is unchanged.

`tools/run-physics-tests.sh` checks the linkage, ram envelopes, intake limits
and mixed-load discharge. `tools/start-loader-validation.ps1` runs the following
scenarios in the normal world without loading or overwriting user saves.

- E lowers the excavator into contact, holds it and digs from a stationary chassis.
- F scoops from a pile, backs clear, loads both haulers in turn and drives each
  under load before tipping. It checks clearance, retention, deposition, moving
  wall contact, airborne save/restore, capture in motion and overflow.

E and F compare per-material inventories across the ground, airborne packets and
vehicles. The sum of absolute mass errors must stay below 0.00001 tonnes and
below one millionth of the transferred payload mass.
