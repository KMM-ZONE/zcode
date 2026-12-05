import { createRequire } from 'node:module';
const api = createRequire(import.meta.url)('./index.js');
export const { ZCode, ZCodeStatus, ZCodeFill, ZCodeVerifyResult, ZCodeGenerateError, centerImage, grayscaleFromRgba } = api;
export default api;
