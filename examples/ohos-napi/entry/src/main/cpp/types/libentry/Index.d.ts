export const runSelfDrawnDemo: (content: object) => number;
export const setPageSize: (width: number, height: number) => number;
export const setVpPerPx: (vpPerPx: number) => number;
export const probe: () => string;
export const runSelfTest: (step: number) => string;
export const selfTestSummary: () => string;
export const runStressTest: (mode: number) => string;
export const registerTimingListener: (callback: (mode: number) => void) => number;
export const runTimingStep: (mode: number, action: number, delayMs: number) => string;
