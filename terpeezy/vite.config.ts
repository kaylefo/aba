import { defineConfig } from "vite";

export default defineConfig({
  preview: {
    allowedHosts: true,
    host: true,
  },
  server: {
    host: true,
    allowedHosts: true,
  },
});
