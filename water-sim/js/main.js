import * as THREE from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import { RoomEnvironment } from "three/addons/environments/RoomEnvironment.js";
import { SPHFluid } from "./sph.js";
import { BoxJiggler } from "./jiggle.js";

const canvas = document.getElementById("c");
const fpsEl = document.getElementById("fps");
const particlesEl = document.getElementById("particles");

function fail(msg) {
  const el = document.createElement("div");
  el.style.cssText =
    "position:fixed;inset:0;display:grid;place-items:center;padding:2rem;text-align:center;background:#0b1219;color:#e8f4ff;font:14px/1.5 'IBM Plex Mono',monospace;z-index:99";
  el.innerHTML = `<div><strong style="font-family:Syne,sans-serif;font-size:1.6rem">WebGL required</strong><p style="margin-top:0.8rem;color:#8aa0b4;max-width:28rem">${msg}</p></div>`;
  document.body.appendChild(el);
  throw new Error(msg);
}

let renderer;
try {
  renderer = new THREE.WebGLRenderer({
    canvas,
    antialias: true,
    alpha: false,
    powerPreference: "high-performance",
  });
} catch (e) {
  fail("Could not create a WebGL context. Open this page in a desktop browser with hardware acceleration.");
}
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.15;
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0b1219);
scene.fog = new THREE.FogExp2(0x0b1219, 0.045);

const camera = new THREE.PerspectiveCamera(42, window.innerWidth / window.innerHeight, 0.05, 80);
camera.position.set(3.4, 2.15, 4.2);

const controls = new OrbitControls(camera, canvas);
controls.enableDamping = true;
controls.dampingFactor = 0.06;
controls.minDistance = 2.2;
controls.maxDistance = 10;
controls.target.set(0, 0.15, 0);

const pmrem = new THREE.PMREMGenerator(renderer);
scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;

// Floor / stage
const stage = new THREE.Mesh(
  new THREE.CircleGeometry(6.5, 64),
  new THREE.MeshStandardMaterial({
    color: 0x101820,
    roughness: 0.88,
    metalness: 0.15,
  })
);
stage.rotation.x = -Math.PI / 2;
stage.position.y = -1.35;
stage.receiveShadow = true;
scene.add(stage);

const ring = new THREE.Mesh(
  new THREE.RingGeometry(1.55, 1.72, 64),
  new THREE.MeshStandardMaterial({
    color: 0x3dd6c6,
    emissive: 0x1a6a62,
    emissiveIntensity: 0.55,
    roughness: 0.4,
    metalness: 0.6,
    side: THREE.DoubleSide,
  })
);
ring.rotation.x = -Math.PI / 2;
ring.position.y = -1.34;
scene.add(ring);

// Lights
const hemi = new THREE.HemisphereLight(0xb8d4ff, 0x1a2420, 0.55);
scene.add(hemi);

const key = new THREE.DirectionalLight(0xfff2e0, 2.1);
key.position.set(4.5, 7, 3.2);
key.castShadow = true;
key.shadow.mapSize.set(2048, 2048);
key.shadow.camera.near = 1;
key.shadow.camera.far = 20;
key.shadow.camera.left = -5;
key.shadow.camera.right = 5;
key.shadow.camera.top = 5;
key.shadow.camera.bottom = -5;
key.shadow.bias = -0.0002;
scene.add(key);

const fill = new THREE.DirectionalLight(0x7ec8ff, 0.55);
fill.position.set(-3, 2.5, -4);
scene.add(fill);

const rim = new THREE.PointLight(0x3dd6c6, 18, 12, 2);
rim.position.set(-2.2, 1.8, 2.5);
scene.add(rim);

// Glass box group
const BOX = 2.0;
const HALF = BOX / 2;
const boxGroup = new THREE.Group();
scene.add(boxGroup);

function makeGlassBox() {
  const group = new THREE.Group();

  const glassMat = new THREE.MeshPhysicalMaterial({
    color: 0xffffff,
    metalness: 0,
    roughness: 0.04,
    transmission: 0.92,
    thickness: 0.35,
    ior: 1.5,
    transparent: true,
    opacity: 1,
    envMapIntensity: 1.4,
    clearcoat: 1,
    clearcoatRoughness: 0.05,
    side: THREE.DoubleSide,
    depthWrite: false,
  });

  // Thin shell: open-top look via slightly shorter top face omission — use 5 walls + rim
  const t = 0.045;
  const inner = BOX - t * 2;

  const walls = [
    { size: [BOX, BOX, t], pos: [0, 0, -HALF + t / 2] }, // back
    { size: [BOX, BOX, t], pos: [0, 0, HALF - t / 2] }, // front
    { size: [t, BOX, inner], pos: [-HALF + t / 2, 0, 0] }, // left
    { size: [t, BOX, inner], pos: [HALF - t / 2, 0, 0] }, // right
    { size: [inner, t, inner], pos: [0, -HALF + t / 2, 0] }, // bottom
  ];

  for (const w of walls) {
    const mesh = new THREE.Mesh(new THREE.BoxGeometry(...w.size), glassMat);
    mesh.position.set(...w.pos);
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    group.add(mesh);
  }

  // Top rim
  const rimGeo = new THREE.BoxGeometry(BOX + 0.02, 0.06, BOX + 0.02);
  const rimMat = new THREE.MeshPhysicalMaterial({
    color: 0xd8e8f4,
    metalness: 0.85,
    roughness: 0.22,
    clearcoat: 1,
    envMapIntensity: 1.2,
  });
  const topRim = new THREE.Mesh(rimGeo, rimMat);
  topRim.position.y = HALF - 0.01;
  // Hollow rim via smaller cut — approximate with 4 bars
  group.remove(topRim);

  const barMat = rimMat;
  const bars = [
    { s: [BOX + 0.04, 0.07, 0.08], p: [0, HALF - 0.02, -HALF + 0.02] },
    { s: [BOX + 0.04, 0.07, 0.08], p: [0, HALF - 0.02, HALF - 0.02] },
    { s: [0.08, 0.07, BOX - 0.08], p: [-HALF + 0.02, HALF - 0.02, 0] },
    { s: [0.08, 0.07, BOX - 0.08], p: [HALF - 0.02, HALF - 0.02, 0] },
  ];
  for (const b of bars) {
    const m = new THREE.Mesh(new THREE.BoxGeometry(...b.s), barMat);
    m.position.set(...b.p);
    m.castShadow = true;
    group.add(m);
  }

  // Invisible collision visual edge (subtle wire)
  const edges = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(BOX * 0.995, BOX * 0.995, BOX * 0.995)),
    new THREE.LineBasicMaterial({ color: 0xa8d4ff, transparent: true, opacity: 0.18 })
  );
  group.add(edges);

  return group;
}

const glass = makeGlassBox();
boxGroup.add(glass);

// Water particles
const PARTICLE_COUNT = Math.min(2800, Math.floor(2400 * (window.innerWidth > 900 ? 1 : 0.72)));
const fluid = new SPHFluid({
  particleCount: PARTICLE_COUNT,
  half: HALF - 0.08,
  h: 0.095,
  viscosity: 0.14,
  gasConstant: 1400,
  gravity: -9.5,
});

const waterUniforms = {
  uTime: { value: 0 },
  uLightDir: { value: new THREE.Vector3(0.45, 0.85, 0.3).normalize() },
};

const waterMat = new THREE.ShaderMaterial({
  uniforms: waterUniforms,
  transparent: true,
  depthWrite: false,
  blending: THREE.NormalBlending,
  vertexShader: /* glsl */ `
    attribute float aFoam;
    attribute float aDensity;
    varying vec3 vWorldNormal;
    varying vec3 vWorldPos;
    varying float vFoam;
    varying float vViewZ;
    varying vec3 vLocalPos;

    void main() {
      vFoam = aFoam;
      vLocalPos = position;
      vec3 transformed = position;
      vec4 world = modelMatrix * instanceMatrix * vec4(transformed, 1.0);
      vWorldPos = world.xyz;
      vWorldNormal = normalize(mat3(modelMatrix) * mat3(instanceMatrix) * normal);
      vec4 mv = viewMatrix * world;
      vViewZ = -mv.z;
      gl_Position = projectionMatrix * mv;
    }
  `,
  fragmentShader: /* glsl */ `
    uniform float uTime;
    uniform vec3 uLightDir;
    varying vec3 vWorldNormal;
    varying vec3 vWorldPos;
    varying float vFoam;
    varying float vViewZ;
    varying vec3 vLocalPos;

    void main() {
      vec3 N = normalize(vWorldNormal);
      vec3 V = normalize(cameraPosition - vWorldPos);
      float ndotv = clamp(dot(N, V), 0.0, 1.0);
      float fresnel = pow(1.0 - ndotv, 2.8);

      // Beer-Lambert-ish depth color
      float depthCue = clamp((-vLocalPos.y + 1.0) * 0.45, 0.0, 1.0);
      vec3 shallow = vec3(0.45, 0.85, 0.95);
      vec3 deep = vec3(0.02, 0.22, 0.48);
      vec3 mid = vec3(0.08, 0.48, 0.72);
      vec3 base = mix(shallow, mid, depthCue);
      base = mix(base, deep, depthCue * depthCue);

      float diff = clamp(dot(N, uLightDir), 0.0, 1.0);
      vec3 H = normalize(uLightDir + V);
      float spec = pow(clamp(dot(N, H), 0.0, 1.0), 96.0);
      float spec2 = pow(clamp(dot(N, H), 0.0, 1.0), 18.0);

      // Caustic shimmer
      float c = sin(vWorldPos.x * 9.0 + uTime * 2.2) * sin(vWorldPos.z * 8.0 - uTime * 1.7);
      c = c * 0.5 + 0.5;
      base += vec3(0.15, 0.35, 0.4) * c * 0.12 * (1.0 - depthCue);

      vec3 col = base * (0.35 + 0.65 * diff);
      col += vec3(0.85, 0.95, 1.0) * spec * 0.85;
      col += vec3(0.4, 0.7, 0.9) * spec2 * 0.25;
      col = mix(col, vec3(0.92, 0.97, 1.0), fresnel * 0.72);

      // Foam / spray
      float foam = smoothstep(0.25, 0.85, vFoam);
      col = mix(col, vec3(0.93, 0.97, 1.0), foam * 0.75);

      float alpha = mix(0.42, 0.78, fresnel);
      alpha = mix(alpha, 0.9, foam);
      alpha *= smoothstep(12.0, 2.0, vViewZ);

      gl_FragColor = vec4(col, alpha);
    }
  `,
});

const sphereGeo = new THREE.SphereGeometry(0.072, 14, 12);
const waterMesh = new THREE.InstancedMesh(sphereGeo, waterMat, PARTICLE_COUNT);
waterMesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
waterMesh.frustumCulled = false;
boxGroup.add(waterMesh);

const foamAttr = new Float32Array(PARTICLE_COUNT);
const foamBuffer = new THREE.InstancedBufferAttribute(foamAttr, 1);
waterMesh.geometry.setAttribute("aFoam", foamBuffer);

// Bottom caustic catcher inside the glass
const causticCanvas = document.createElement("canvas");
causticCanvas.width = 128;
causticCanvas.height = 128;
const ctx = causticCanvas.getContext("2d");
const causticTex = new THREE.CanvasTexture(causticCanvas);
causticTex.wrapS = causticTex.wrapT = THREE.RepeatWrapping;
causticTex.colorSpace = THREE.SRGBColorSpace;

function paintCaustics(t) {
  const w = causticCanvas.width;
  const h = causticCanvas.height;
  const img = ctx.createImageData(w, h);
  const d = img.data;
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const u = x / w;
      const v = y / h;
      const n =
        Math.sin((u * 14 + t * 0.7) + Math.sin(v * 9 + t * 0.5)) *
        Math.sin((v * 12 - t * 0.55) + Math.cos(u * 8 - t * 0.4));
      const b = Math.pow(0.55 + 0.45 * n, 2.2);
      const i = (y * w + x) * 4;
      d[i] = 20 + b * 90;
      d[i + 1] = 80 + b * 140;
      d[i + 2] = 120 + b * 120;
      d[i + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
  causticTex.needsUpdate = true;
}
paintCaustics(0);

const causticFloor = new THREE.Mesh(
  new THREE.PlaneGeometry(BOX * 0.88, BOX * 0.88),
  new THREE.MeshStandardMaterial({
    map: causticTex,
    transparent: true,
    opacity: 0.55,
    roughness: 0.6,
    metalness: 0.1,
    depthWrite: false,
  })
);
causticFloor.rotation.x = -Math.PI / 2;
causticFloor.position.y = -HALF + 0.06;
boxGroup.add(causticFloor);

// Soft body of water: translucent volume slab for depth
const volumeMat = new THREE.MeshPhysicalMaterial({
  color: 0x1a6a9a,
  metalness: 0,
  roughness: 0.15,
  transmission: 0.55,
  thickness: 1.2,
  ior: 1.333,
  transparent: true,
  opacity: 0.35,
  envMapIntensity: 0.8,
  depthWrite: false,
});
const volume = new THREE.Mesh(new THREE.BoxGeometry(BOX * 0.86, 0.2, BOX * 0.86), volumeMat);
volume.position.y = -HALF + 0.35;
boxGroup.add(volume);

const jiggler = new BoxJiggler();
const dummy = new THREE.Object3D();

// UI
const jiggleSlider = document.getElementById("jiggle");
const viscositySlider = document.getElementById("viscosity");
const fillSlider = document.getElementById("fill");
document.getElementById("shake").addEventListener("click", () => {
  jiggler.hardShake();
  fluid.impulse(
    (Math.random() * 2 - 1) * 35,
    Math.random() * 20,
    (Math.random() * 2 - 1) * 35
  );
});
document.getElementById("reset").addEventListener("click", () => {
  fluid.setFill(Number(fillSlider.value) / 100);
});

jiggleSlider.addEventListener("input", () => jiggler.setStrength(Number(jiggleSlider.value) / 100));
viscositySlider.addEventListener("input", () => {
  fluid.viscosity = 0.02 + (Number(viscositySlider.value) / 100) * 0.45;
});
fillSlider.addEventListener("change", () => {
  fluid.setFill(Number(fillSlider.value) / 100);
});

jiggler.setStrength(Number(jiggleSlider.value) / 100);
fluid.viscosity = 0.02 + (Number(viscositySlider.value) / 100) * 0.45;
particlesEl.textContent = `${PARTICLE_COUNT.toLocaleString()} particles`;

let last = performance.now();
let fpsAccum = 0;
let fpsFrames = 0;
let fpsTimer = 0;

function syncParticles() {
  const { pos, color, n } = fluid;
  let minY = Infinity;
  let maxY = -Infinity;
  for (let i = 0; i < n; i++) {
    const o = i * 3;
    const y = pos[o + 1];
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
    dummy.position.set(pos[o], y, pos[o + 2]);
    const foam = color[i];
    const scale = 0.85 + foam * 0.45;
    dummy.scale.setScalar(scale);
    dummy.updateMatrix();
    waterMesh.setMatrixAt(i, dummy.matrix);
    foamAttr[i] = foam;
  }
  waterMesh.instanceMatrix.needsUpdate = true;
  foamBuffer.needsUpdate = true;

  // Approximate filled volume slab
  const fillH = Math.max(0.12, maxY - minY);
  volume.scale.set(1, fillH / 0.2, 1);
  volume.position.y = (minY + maxY) * 0.5;
  volumeMat.opacity = 0.22 + Math.min(0.25, fillH * 0.08);
}

function onResize() {
  const w = window.innerWidth;
  const h = window.innerHeight;
  camera.aspect = w / h;
  camera.updateProjectionMatrix();
  renderer.setSize(w, h);
}
window.addEventListener("resize", onResize);

function frame(now) {
  const dt = Math.min(0.033, (now - last) / 1000);
  last = now;

  const pose = jiggler.update(dt);
  boxGroup.position.set(pose.position.x, pose.position.y, pose.position.z);
  boxGroup.rotation.set(pose.rotation.x, pose.rotation.y, pose.rotation.z);

  // Fictitious acceleration into SPH
  fluid.extAccel.x = pose.accel.x;
  fluid.extAccel.y = pose.accel.y;
  fluid.extAccel.z = pose.accel.z;

  fluid.step(dt);
  syncParticles();

  waterUniforms.uTime.value = now * 0.001;
  if ((fpsFrames & 3) === 0) paintCaustics(now * 0.001);
  rim.intensity = 14 + Math.sin(now * 0.002) * 4;

  controls.update();
  renderer.render(scene, camera);

  fpsFrames++;
  fpsAccum += dt;
  fpsTimer += dt;
  if (fpsTimer > 0.4) {
    const fps = Math.round(fpsFrames / fpsAccum);
    fpsEl.textContent = `${fps} fps`;
    fpsFrames = 0;
    fpsAccum = 0;
    fpsTimer = 0;
  }

  requestAnimationFrame(frame);
}

syncParticles();
requestAnimationFrame(frame);
