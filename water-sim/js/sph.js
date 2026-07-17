/**
 * Weakly-compressible SPH in a unit box [-half, half]^3.
 * Simulation runs in box-local space; world jiggling enters as fictitious accel.
 */
export class SPHFluid {
  constructor({
    particleCount = 2200,
    half = 0.92,
    restDensity = 1000,
    gasConstant = 1200,
    viscosity = 0.12,
    particleMass = null,
    h = 0.085,
    gravity = -9.8,
  } = {}) {
    this.n = particleCount;
    this.half = half;
    this.restDensity = restDensity;
    this.gasConstant = gasConstant;
    this.viscosity = viscosity;
    this.h = h;
    this.h2 = h * h;
    this.gravity = gravity;

    // Kernel constants (3D poly6 / spiky / viscosity)
    const h9 = Math.pow(h, 9);
    const h6 = Math.pow(h, 6);
    this.poly6 = 315 / (64 * Math.PI * h9);
    this.spikyGrad = -45 / (Math.PI * h6);
    this.viscLap = 45 / (Math.PI * h6);

    this.pos = new Float32Array(this.n * 3);
    this.vel = new Float32Array(this.n * 3);
    this.force = new Float32Array(this.n * 3);
    this.density = new Float32Array(this.n);
    this.pressure = new Float32Array(this.n);
    this.color = new Float32Array(this.n); // foam / speed cue

    // Spatial hash
    this.cellSize = h;
    this.hash = new Map();
    this.neighbors = Array.from({ length: this.n }, () => []);

    this.mass = particleMass ?? restDensity * Math.pow(h * 0.55, 3);
    this.fillRatio = 0.55;
    /** Continuous fictitious acceleration from the jiggling box */
    this.extAccel = { x: 0, y: 0, z: 0 };
    /** Decaying one-shot impulses (hard shake, etc.) */
    this.impulseAccel = { x: 0, y: 0, z: 0 };

    this.reset();
  }

  setFill(ratio) {
    this.fillRatio = Math.min(0.9, Math.max(0.15, ratio));
    this.reset();
  }

  reset() {
    const { n, half, pos, vel, fillRatio } = this;
    const waterTop = -half + (2 * half) * fillRatio;
    let i = 0;
    // Hex-ish packing for quieter rest state
    const spacing = this.h * 0.55;
    for (let y = -half + spacing; y < waterTop && i < n; y += spacing) {
      const row = Math.round((y + half) / spacing);
      const xOff = (row % 2) * spacing * 0.5;
      for (let z = -half + spacing; z < half - spacing && i < n; z += spacing) {
        const col = Math.round((z + half) / spacing);
        const zOff = (col % 2) * spacing * 0.25;
        for (let x = -half + spacing + xOff; x < half - spacing && i < n; x += spacing) {
          const o = i * 3;
          pos[o] = x + (Math.random() - 0.5) * spacing * 0.08;
          pos[o + 1] = y + zOff * 0.15 + (Math.random() - 0.5) * spacing * 0.05;
          pos[o + 2] = z + (Math.random() - 0.5) * spacing * 0.08;
          vel[o] = vel[o + 1] = vel[o + 2] = 0;
          i++;
        }
      }
    }
    // Fill any remainder near the surface
    while (i < n) {
      const o = i * 3;
      pos[o] = (Math.random() * 2 - 1) * (half - spacing);
      pos[o + 1] = waterTop - Math.random() * spacing * 3;
      pos[o + 2] = (Math.random() * 2 - 1) * (half - spacing);
      vel[o] = vel[o + 1] = vel[o + 2] = 0;
      i++;
    }
  }

  impulse(ax, ay, az) {
    this.impulseAccel.x += ax;
    this.impulseAccel.y += ay;
    this.impulseAccel.z += az;
  }

  hashKey(ix, iy, iz) {
    return ((ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791)) >>> 0;
  }

  buildHash() {
    this.hash.clear();
    const { n, pos, cellSize, hash } = this;
    const inv = 1 / cellSize;
    for (let i = 0; i < n; i++) {
      const o = i * 3;
      const ix = Math.floor(pos[o] * inv);
      const iy = Math.floor(pos[o + 1] * inv);
      const iz = Math.floor(pos[o + 2] * inv);
      const key = this.hashKey(ix, iy, iz);
      let bucket = hash.get(key);
      if (!bucket) {
        bucket = [];
        hash.set(key, bucket);
      }
      bucket.push(i);
    }
  }

  queryNeighbors() {
    const { n, pos, h2, cellSize, hash, neighbors } = this;
    const inv = 1 / cellSize;
    for (let i = 0; i < n; i++) {
      const list = neighbors[i];
      list.length = 0;
      const o = i * 3;
      const px = pos[o];
      const py = pos[o + 1];
      const pz = pos[o + 2];
      const ix = Math.floor(px * inv);
      const iy = Math.floor(py * inv);
      const iz = Math.floor(pz * inv);
      for (let dx = -1; dx <= 1; dx++) {
        for (let dy = -1; dy <= 1; dy++) {
          for (let dz = -1; dz <= 1; dz++) {
            const bucket = hash.get(this.hashKey(ix + dx, iy + dy, iz + dz));
            if (!bucket) continue;
            for (let k = 0; k < bucket.length; k++) {
              const j = bucket[k];
              if (j === i) continue;
              const jo = j * 3;
              const rx = px - pos[jo];
              const ry = py - pos[jo + 1];
              const rz = pz - pos[jo + 2];
              const d2 = rx * rx + ry * ry + rz * rz;
              if (d2 < h2) list.push(j);
            }
          }
        }
      }
    }
  }

  computeDensityPressure() {
    const { n, pos, density, pressure, neighbors, mass, poly6, h2, restDensity, gasConstant } = this;
    for (let i = 0; i < n; i++) {
      let rho = mass * poly6 * h2 * h2 * h2; // self contribution (r=0)
      const list = neighbors[i];
      const o = i * 3;
      const px = pos[o];
      const py = pos[o + 1];
      const pz = pos[o + 2];
      for (let k = 0; k < list.length; k++) {
        const j = list[k];
        const jo = j * 3;
        const rx = px - pos[jo];
        const ry = py - pos[jo + 1];
        const rz = pz - pos[jo + 2];
        const d2 = rx * rx + ry * ry + rz * rz;
        const m = h2 - d2;
        rho += mass * poly6 * m * m * m;
      }
      density[i] = Math.max(rho, restDensity * 0.05);
      pressure[i] = gasConstant * (density[i] - restDensity);
    }
  }

  computeForces() {
    const {
      n, pos, vel, force, density, pressure, color, neighbors,
      mass, spikyGrad, viscLap, viscosity, h, gravity, extAccel, impulseAccel,
    } = this;

    const axExt = extAccel.x + impulseAccel.x;
    const ayExt = gravity + extAccel.y + impulseAccel.y;
    const azExt = extAccel.z + impulseAccel.z;

    for (let i = 0; i < n; i++) {
      let fx = mass * axExt;
      let fy = mass * ayExt;
      let fz = mass * azExt;

      const list = neighbors[i];
      const o = i * 3;
      const px = pos[o];
      const py = pos[o + 1];
      const pz = pos[o + 2];
      const vx = vel[o];
      const vy = vel[o + 1];
      const vz = vel[o + 2];
      const pi = pressure[i];
      const di = density[i];

      for (let k = 0; k < list.length; k++) {
        const j = list[k];
        const jo = j * 3;
        const rx = px - pos[jo];
        const ry = py - pos[jo + 1];
        const rz = pz - pos[jo + 2];
        const dist = Math.sqrt(rx * rx + ry * ry + rz * rz) + 1e-8;
        if (dist >= h) continue;

        const dj = density[j];
        const shared = (pi + pressure[j]) / (2 * dj);
        const w = spikyGrad * (h - dist) * (h - dist);
        const coeff = -mass * shared * w / dist;
        fx += coeff * rx;
        fy += coeff * ry;
        fz += coeff * rz;

        // Viscosity
        const lap = viscLap * (h - dist);
        const visc = viscosity * mass * lap / dj;
        fx += visc * (vel[jo] - vx);
        fy += visc * (vel[jo + 1] - vy);
        fz += visc * (vel[jo + 2] - vz);
      }

      force[o] = fx;
      force[o + 1] = fy;
      force[o + 2] = fz;

      const speed = Math.sqrt(vx * vx + vy * vy + vz * vz);
      color[i] = Math.min(1, speed * 0.12 + Math.max(0, -pressure[i]) * 0.0002);
    }
  }

  integrate(dt) {
    const { n, pos, vel, force, mass, half } = this;
    const damp = 0.38;
    const eps = this.h * 0.35;
    const invMass = 1 / mass;

    for (let i = 0; i < n; i++) {
      const o = i * 3;
      const ax = force[o] * invMass;
      const ay = force[o + 1] * invMass;
      const az = force[o + 2] * invMass;

      vel[o] += ax * dt;
      vel[o + 1] += ay * dt;
      vel[o + 2] += az * dt;

      // Mild velocity clamp for stability
      const sp2 = vel[o] * vel[o] + vel[o + 1] * vel[o + 1] + vel[o + 2] * vel[o + 2];
      const maxSp = 8;
      if (sp2 > maxSp * maxSp) {
        const s = maxSp / Math.sqrt(sp2);
        vel[o] *= s;
        vel[o + 1] *= s;
        vel[o + 2] *= s;
      }

      pos[o] += vel[o] * dt;
      pos[o + 1] += vel[o + 1] * dt;
      pos[o + 2] += vel[o + 2] * dt;

      // Soft box walls
      for (let a = 0; a < 3; a++) {
        const lim = half - eps * 0.25;
        if (pos[o + a] < -lim) {
          pos[o + a] = -lim;
          vel[o + a] *= -damp;
        } else if (pos[o + a] > lim) {
          pos[o + a] = lim;
          vel[o + a] *= -damp;
        }
      }
    }
  }

  step(dt) {
    const clamped = Math.min(dt, 1 / 30);
    const steps = clamped > 1 / 90 ? 3 : 2;
    const h = clamped / steps;
    for (let s = 0; s < steps; s++) {
      this.buildHash();
      this.queryNeighbors();
      this.computeDensityPressure();
      this.computeForces();
      this.integrate(h);
    }
    // Decay one-shot impulses only
    this.impulseAccel.x *= 0.88;
    this.impulseAccel.y *= 0.88;
    this.impulseAccel.z *= 0.88;
  }
}
