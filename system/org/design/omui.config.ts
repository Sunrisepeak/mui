// The organisation's page: its design is Meng Studio's (design.*), in development; it ships as pictures.
import { defineConfig } from "omui/define";

export default defineConfig({
  agent: { development: "development", release: "dual-user" },
  record: { development: "full", release: "errors" },
  designer: { development: true, release: false },
});
