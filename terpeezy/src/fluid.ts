/**
 * Terpeezy fluid field — GPU metaballs with soft-body spring physics.
 * Pointer / touch / device orientation drive the resin.
 */

export type FluidOptions = {
  canvas: HTMLCanvasElement;
  reducedMotion?: boolean;
};

type Blob = {
  x: number;
  y: number;
  vx: number;
  vy: number;
  r: number;
  targetX: number;
  targetY: number;
  hue: number;
  mass: number;
};

const VERT = `#version 300 es
in vec2 a_pos;
void main() {
  gl_Position = vec4(a_pos, 0.0, 1.0);
}`;

const FRAG = `#version 300 es
precision highp float;
out vec4 outColor;

uniform vec2 u_res;
uniform float u_time;
uniform int u_count;
uniform vec3 u_blobs[24]; // xy = pos, z = radius
uniform vec3 u_cols[24];  // rgb

float hash(vec2 p) {
  return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  float a = hash(i);
  float b = hash(i + vec2(1.0, 0.0));
  float c = hash(i + vec2(0.0, 1.0));
  float d = hash(i + vec2(1.0, 1.0));
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}

void main() {
  vec2 uv = gl_FragCoord.xy / u_res;
  vec2 p = gl_FragCoord.xy;

  // Living paper wash
  float n = noise(uv * 3.0 + u_time * 0.05);
  float n2 = noise(uv * 7.0 - u_time * 0.08);
  vec3 bg = mix(vec3(0.94, 0.98, 0.72), vec3(0.78, 0.95, 0.88), uv.y);
  bg = mix(bg, vec3(1.0, 0.86, 0.55), n * 0.35);
  bg += vec3(0.05, 0.08, 0.02) * n2;

  float field = 0.0;
  vec3 colAcc = vec3(0.0);
  float wSum = 0.0;

  for (int i = 0; i < 24; i++) {
    if (i >= u_count) break;
    vec2 c = u_blobs[i].xy;
    float r = u_blobs[i].z;
    float d = length(p - c);
    float w = (r * r) / (d * d + 1.0);
    field += w;
    colAcc += u_cols[i] * w;
    wSum += w;
  }

  vec3 resin = colAcc / max(wSum, 0.0001);

  // Iridescent oil-slick rim + internal swirl
  float edge = smoothstep(0.85, 1.35, field) - smoothstep(1.35, 2.4, field);
  float swirl = noise(uv * 9.0 + vec2(field, u_time * 0.2));
  vec3 iridescence = vec3(
    0.55 + 0.45 * sin(u_time + field * 2.0 + uv.x * 6.0),
    0.78 + 0.22 * cos(u_time * 0.7 + field * 1.5 + swirl * 4.0),
    0.28 + 0.5 * sin(u_time * 1.3 + uv.y * 4.0)
  );
  // Terpene flash — chartreuse / coral / jade chords
  vec3 flash = vec3(0.92, 1.0, 0.35) * sin(field * 3.0 + u_time) * 0.5 + 0.5;
  flash = mix(flash, vec3(1.0, 0.42, 0.22), swirl);
  flash = mix(flash, vec3(0.05, 0.85, 0.65), n2);

  float body = smoothstep(0.92, 1.5, field);
  float core = smoothstep(1.6, 2.8, field);
  float gloss = pow(max(0.0, 1.0 - abs(field - 1.35) * 0.65), 3.0);

  vec3 color = mix(bg, resin, body);
  color = mix(color, resin * 1.15 + flash * 0.25, core * 0.65);
  color = mix(color, iridescence, edge * 0.62 * body);
  color += gloss * 0.28 * body;
  color += flash * edge * 0.18;

  // Soft vignette for focus without going dark-mode
  float vig = smoothstep(1.4, 0.2, length(uv - 0.5));
  color = mix(color * 0.94, color, vig);

  outColor = vec4(color, 1.0);
}`;

function hslToRgb(h: number, s: number, l: number): [number, number, number] {
  const a = s * Math.min(l, 1 - l);
  const f = (n: number) => {
    const k = (n + h * 12) % 12;
    return l - a * Math.max(Math.min(k - 3, 9 - k, 1), -1);
  };
  return [f(0), f(8), f(4)];
}

export class FluidField {
  private canvas: HTMLCanvasElement;
  private gl: WebGL2RenderingContext | null;
  private program: WebGLProgram | null = null;
  private blobs: Blob[] = [];
  private pointer = { x: 0, y: 0, active: false };
  private raf = 0;
  private start = performance.now();
  private reducedMotion: boolean;
  private running = false;
  private uniforms: Record<string, WebGLUniformLocation | null> = {};
  private fallbackCtx: CanvasRenderingContext2D | null = null;

  constructor(opts: FluidOptions) {
    this.canvas = opts.canvas;
    this.reducedMotion = !!opts.reducedMotion;
    this.gl = this.canvas.getContext("webgl2", {
      antialias: false,
      alpha: false,
      powerPreference: "high-performance",
    });

    this.initBlobs();
    this.bindInput();

    if (this.gl) {
      this.initGL(this.gl);
    } else {
      this.fallbackCtx = this.canvas.getContext("2d");
    }

    this.resize();
    window.addEventListener("resize", () => this.resize());
  }

  startLoop() {
    if (this.running) return;
    this.running = true;
    const tick = () => {
      this.raf = requestAnimationFrame(tick);
      this.step();
      this.draw();
    };
    tick();
  }

  stop() {
    this.running = false;
    cancelAnimationFrame(this.raf);
  }

  setAccentHue(hue: number) {
    // Shift a few blobs toward the selected strain hue
    for (let i = 0; i < Math.min(4, this.blobs.length); i++) {
      this.blobs[i].hue = (hue + i * 18) % 360;
    }
  }

  private initBlobs() {
    const palette = [72, 28, 160, 42, 12, 190, 95, 50, 8, 140, 55, 200];
    const count = window.innerWidth < 640 ? 12 : 16;
    for (let i = 0; i < count; i++) {
      const r = 48 + Math.random() * 110;
      this.blobs.push({
        x: 0,
        y: 0,
        vx: 0,
        vy: 0,
        r,
        targetX: 0,
        targetY: 0,
        hue: palette[i % palette.length],
        mass: r * 0.02,
      });
    }
  }

  private bindInput() {
    const set = (clientX: number, clientY: number, active: boolean) => {
      const rect = this.canvas.getBoundingClientRect();
      this.pointer.x = ((clientX - rect.left) / rect.width) * this.canvas.width;
      this.pointer.y = ((clientY - rect.top) / rect.height) * this.canvas.height;
      this.pointer.active = active;
    };

    window.addEventListener(
      "pointermove",
      (e) => set(e.clientX, e.clientY, true),
      { passive: true },
    );
    window.addEventListener(
      "pointerdown",
      (e) => set(e.clientX, e.clientY, true),
      { passive: true },
    );
    window.addEventListener("pointerup", () => {
      this.pointer.active = false;
    });

    window.addEventListener(
      "deviceorientation",
      (e) => {
        if (e.gamma == null || e.beta == null) return;
        const w = this.canvas.width;
        const h = this.canvas.height;
        this.pointer.x = w * 0.5 + (e.gamma / 45) * w * 0.35;
        this.pointer.y = h * 0.5 + ((e.beta - 45) / 45) * h * 0.25;
        this.pointer.active = true;
      },
      { passive: true },
    );
  }

  private resize() {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const w = window.innerWidth;
    const h = window.innerHeight;
    this.canvas.width = Math.floor(w * dpr);
    this.canvas.height = Math.floor(h * dpr);
    this.canvas.style.width = `${w}px`;
    this.canvas.style.height = `${h}px`;

    if (this.gl) {
      this.gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    }

    // Scatter targets on first layout / resize
    this.blobs.forEach((b, i) => {
      const t = (i / this.blobs.length) * Math.PI * 2;
      b.targetX = this.canvas.width * (0.5 + Math.cos(t) * 0.22);
      b.targetY = this.canvas.height * (0.42 + Math.sin(t * 1.3) * 0.18);
      if (!b.x && !b.y) {
        b.x = b.targetX;
        b.y = b.targetY;
      }
    });
  }

  private compile(gl: WebGL2RenderingContext, type: number, src: string) {
    const sh = gl.createShader(type)!;
    gl.shaderSource(sh, src);
    gl.compileShader(sh);
    if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
      throw new Error(gl.getShaderInfoLog(sh) || "shader compile failed");
    }
    return sh;
  }

  private initGL(gl: WebGL2RenderingContext) {
    const vs = this.compile(gl, gl.VERTEX_SHADER, VERT);
    const fs = this.compile(gl, gl.FRAGMENT_SHADER, FRAG);
    const prog = gl.createProgram()!;
    gl.attachShader(prog, vs);
    gl.attachShader(prog, fs);
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
      throw new Error(gl.getProgramInfoLog(prog) || "program link failed");
    }
    this.program = prog;
    gl.useProgram(prog);

    const buf = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buf);
    gl.bufferData(
      gl.ARRAY_BUFFER,
      new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]),
      gl.STATIC_DRAW,
    );
    const loc = gl.getAttribLocation(prog, "a_pos");
    gl.enableVertexAttribArray(loc);
    gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);

    for (const name of ["u_res", "u_time", "u_count", "u_blobs", "u_cols"]) {
      this.uniforms[name] = gl.getUniformLocation(prog, name);
    }
  }

  private step() {
    const w = this.canvas.width;
    const h = this.canvas.height;
    const t = (performance.now() - this.start) * 0.001;
    const damp = this.reducedMotion ? 0.92 : 0.86;
    const attract = this.reducedMotion ? 0.004 : 0.012;

    this.blobs.forEach((b, i) => {
      const orbit = this.reducedMotion ? 0 : 1;
      b.targetX =
        w * (0.5 + Math.cos(t * 0.35 + i) * 0.2 * orbit) +
        Math.sin(t * 0.55 + i * 1.7) * w * 0.05 * orbit;
      b.targetY =
        h * (0.4 + Math.sin(t * 0.28 + i * 0.9) * 0.16 * orbit) +
        Math.cos(t * 0.4 + i) * h * 0.04 * orbit;

      if (this.pointer.active) {
        const dx = this.pointer.x - b.x;
        const dy = this.pointer.y - b.y;
        const dist = Math.hypot(dx, dy) + 1;
        const pull = Math.min(2.2, (b.r * 18) / dist);
        b.vx += (dx / dist) * pull * attract * 8;
        b.vy += (dy / dist) * pull * attract * 8;
      }

      b.vx += (b.targetX - b.x) * attract;
      b.vy += (b.targetY - b.y) * attract;

      // Soft mutual repulsion / attraction (metaball clustering)
      for (let j = i + 1; j < this.blobs.length; j++) {
        const o = this.blobs[j];
        const dx = o.x - b.x;
        const dy = o.y - b.y;
        const dist = Math.hypot(dx, dy) + 0.01;
        const minD = (b.r + o.r) * 0.55;
        if (dist < minD) {
          const f = ((minD - dist) / minD) * 0.35;
          const nx = dx / dist;
          const ny = dy / dist;
          b.vx -= nx * f;
          b.vy -= ny * f;
          o.vx += nx * f;
          o.vy += ny * f;
        } else if (dist < minD * 2.2) {
          const f = 0.008;
          b.vx += (dx / dist) * f;
          b.vy += (dy / dist) * f;
        }
      }

      b.vx *= damp;
      b.vy *= damp;
      b.x += b.vx;
      b.y += b.vy;

      // Breath scale
      b.r = b.r * 0.99 + (70 + Math.sin(t + i) * 25 + b.mass * 20) * 0.01;
    });
  }

  private draw() {
    const t = (performance.now() - this.start) * 0.001;

    if (this.gl && this.program) {
      const gl = this.gl;
      gl.useProgram(this.program);
      gl.uniform2f(this.uniforms.u_res, this.canvas.width, this.canvas.height);
      gl.uniform1f(this.uniforms.u_time, t);
      gl.uniform1i(this.uniforms.u_count, this.blobs.length);

      const blobData: number[] = [];
      const colData: number[] = [];
      for (let i = 0; i < 24; i++) {
        if (i < this.blobs.length) {
          const b = this.blobs[i];
          blobData.push(b.x, this.canvas.height - b.y, b.r * (window.devicePixelRatio || 1));
          const [r, g, bl] = hslToRgb(b.hue / 360, 0.72, 0.52);
          colData.push(r, g, bl);
        } else {
          blobData.push(0, 0, 0);
          colData.push(0, 0, 0);
        }
      }
      gl.uniform3fv(this.uniforms.u_blobs, new Float32Array(blobData));
      gl.uniform3fv(this.uniforms.u_cols, new Float32Array(colData));
      gl.drawArrays(gl.TRIANGLES, 0, 6);
      return;
    }

    // Canvas2D fallback — still fluid, still wild
    const ctx = this.fallbackCtx;
    if (!ctx) return;
    const { width: w, height: h } = this.canvas;
    const g = ctx.createLinearGradient(0, 0, w, h);
    g.addColorStop(0, "#f0ffb8");
    g.addColorStop(0.5, "#c8f5e0");
    g.addColorStop(1, "#ffe29a");
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    ctx.globalCompositeOperation = "multiply";
    for (const b of this.blobs) {
      const grd = ctx.createRadialGradient(b.x, b.y, 0, b.x, b.y, b.r * 1.8);
      grd.addColorStop(0, `hsla(${b.hue}, 85%, 55%, 0.85)`);
      grd.addColorStop(0.55, `hsla(${b.hue + 20}, 70%, 45%, 0.35)`);
      grd.addColorStop(1, "hsla(0,0%,0%,0)");
      ctx.fillStyle = grd;
      ctx.beginPath();
      ctx.arc(b.x, b.y, b.r * 1.8, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalCompositeOperation = "source-over";
  }
}
