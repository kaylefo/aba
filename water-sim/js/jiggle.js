/**
 * Spring-damper random jiggle for the glass box.
 * Returns pose + acceleration felt in the box frame (fictitious force).
 */
export class BoxJiggler {
  constructor() {
    this.pos = { x: 0, y: 0, z: 0 };
    this.vel = { x: 0, y: 0, z: 0 };
    this.rot = { x: 0, y: 0, z: 0 };
    this.rotVel = { x: 0, y: 0, z: 0 };

    this.target = { x: 0, y: 0, z: 0 };
    this.targetRot = { x: 0, y: 0, z: 0 };

    this.strength = 0.72;
    this.nextKick = 0;
    this.time = 0;

    // Smoothed world accel for fluid
    this.accel = { x: 0, y: 0, z: 0 };
    this._prevVel = { x: 0, y: 0, z: 0 };
  }

  setStrength(s) {
    this.strength = Math.max(0, Math.min(1, s));
  }

  hardShake() {
    const s = 2.8 + this.strength * 4;
    this.vel.x += (Math.random() * 2 - 1) * s;
    this.vel.y += (Math.random() * 2 - 1) * s * 0.7;
    this.vel.z += (Math.random() * 2 - 1) * s;
    this.rotVel.x += (Math.random() * 2 - 1) * s * 0.55;
    this.rotVel.z += (Math.random() * 2 - 1) * s * 0.55;
    this.nextKick = this.time + 0.15;
  }

  update(dt) {
    this.time += dt;
    const s = this.strength;

    if (this.time >= this.nextKick) {
      const amp = 0.08 + s * 0.42;
      const ramp = 0.35 + s * 1.1;
      this.target.x = (Math.random() * 2 - 1) * amp;
      this.target.y = (Math.random() * 2 - 1) * amp * 0.55;
      this.target.z = (Math.random() * 2 - 1) * amp;
      this.targetRot.x = (Math.random() * 2 - 1) * ramp * 0.22;
      this.targetRot.y = (Math.random() * 2 - 1) * ramp * 0.12;
      this.targetRot.z = (Math.random() * 2 - 1) * ramp * 0.22;

      // Occasional sharp kick
      if (Math.random() < 0.22 + s * 0.35) {
        const k = 1.2 + s * 3.5;
        this.vel.x += (Math.random() * 2 - 1) * k;
        this.vel.y += (Math.random() * 2 - 1) * k * 0.55;
        this.vel.z += (Math.random() * 2 - 1) * k;
        this.rotVel.x += (Math.random() * 2 - 1) * k * 0.4;
        this.rotVel.z += (Math.random() * 2 - 1) * k * 0.4;
      }

      this.nextKick = this.time + (0.18 + Math.random() * (0.55 - s * 0.25));
    }

    // Critically-ish damped springs toward wandering targets
    const stiffness = 18 + s * 22;
    const damping = 6.5 + s * 3;

    const integrate = (comp, velKey, target) => {
      const x = this.pos[comp];
      const v = this.vel[velKey];
      const a = stiffness * (target - x) - damping * v;
      this.vel[velKey] = v + a * dt;
      this.pos[comp] = x + this.vel[velKey] * dt;
      return a;
    };

    const ax = integrate("x", "x", this.target.x);
    const ay = integrate("y", "y", this.target.y);
    const az = integrate("z", "z", this.target.z);

    const rs = stiffness * 0.85;
    const rd = damping * 0.9;
    for (const a of ["x", "y", "z"]) {
      const r = this.rot[a];
      const rv = this.rotVel[a];
      const ra = rs * (this.targetRot[a] - r) - rd * rv;
      this.rotVel[a] = rv + ra * dt;
      this.rot[a] = r + this.rotVel[a] * dt;
    }

    // Accel felt by fluid in box frame ≈ −worldAccel (plus gravity tilt from rotation)
    // Approximate: use translational accel and small rotational coupling
    this.accel.x = -ax + this.rot.z * 9.8 * 0.85;
    this.accel.y = -ay;
    this.accel.z = -az - this.rot.x * 9.8 * 0.85;

    return {
      position: this.pos,
      rotation: this.rot,
      accel: this.accel,
    };
  }
}
