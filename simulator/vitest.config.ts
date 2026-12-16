import { defineConfig } from "vitest/config";

export default defineConfig({
  test: {
    environment: "node",
    globals: true,
    include: ["src/**/*.test.ts"],
    coverage: {
      provider: "v8",
      reporter: ["text"],
      include: ["src/**/*.ts"],
      exclude: ["src/**/*.test.ts", "src/index.ts"],
      // Elevação 16/12/2026: medido 97,7% stmts / 96,0% branch —
      // threshold bloqueante em 90 (régua só sobe).
      thresholds: { statements: 90, branches: 90, functions: 90, lines: 90 },
    },
  },
});
