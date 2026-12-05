import type { Style, Fill, Color, GradientStop } from '@kmm-zone/zcode_core';
export type { Style, Fill, Color, GradientStop };

export type Bytes = string | Uint8Array | Buffer;
export type ZCodeStatusName =
  | 'ok' | 'needsPin' | 'notDecodable' | 'unrecoverable' | 'checksum' | 'tampered' | 'expired' | 'wrongPin'
  | 'invalidArgs' | 'outOfMemory' | 'payloadTooBig' | 'weakSecret' | 'badStyle' | 'lowContrast';
export const ZCodeStatus: Readonly<Record<ZCodeStatusName, ZCodeStatusName>>;

export class ZCodeGenerateError extends Error { status: ZCodeStatusName; }

export interface ZCodePayload {
  type: 'permanent' | 'temporary';
  /** The raw bytes. */ data: Buffer;
  /** The bytes as text (UTF-8). */ userId: string;
  /** Unix seconds; 0 for a permanent code. */ expiry: number;
  expiresAt: Date | null;
  hasPin: boolean; keyId: number; layout: number;
}
export interface ZCodeHeader { type: 'permanent' | 'temporary'; expiry: number; expiresAt: Date | null; hasPin: boolean; keyId: number; layout: number; }
export interface ZCodeGeometry { centerX: number; centerY: number; radius: number; axisA: number; axisB: number; angle: number; }

export class ZCodeVerifyResult {
  status: ZCodeStatusName; statusName: string;
  /** Present only when `isValid`. */ payload: ZCodePayload | null;
  /** The non-secret header, even for codes that could not be decrypted (expired, needs a PIN...). */ header: ZCodeHeader | null;
  /** Where the code is in the image, for drawing an overlay. */ geometry: ZCodeGeometry | null;
  readonly isValid: boolean; readonly needsPin: boolean;
}

interface GenerateBase {
  /** Text to store. Give this or `data`. */ userId?: string;
  /** Bytes to store (up to 3400). */ data?: Uint8Array | Buffer;
  /** At least 16 bytes. */ appSecret: Bytes;
  /** 1 to 64 bytes; the code cannot be read without it. Works on permanent and temporary codes. */ pin?: string;
  /** 0 to 255: which secret made the code. */ keyId?: number;
  style?: Style;
}
export interface TemporaryOptions extends GenerateBase { expiry: Date | number; }

export interface VerifyOptions {
  /** 8-bit grayscale, width * height bytes. */ grayscalePixels?: Uint8Array;
  /** RGBA, width * height * 4 bytes (e.g. canvas ImageData.data). */ rgba?: Uint8Array | Uint8ClampedArray;
  width: number; height: number; appSecret: Bytes; enteredPin?: string; currentTime?: Date | number;
}

export const ZCode: {
  readonly maxDataLength: number;
  readonly tierCapacities: number[];
  generatePermanent(o: GenerateBase): string;
  generateTemporary(o: TemporaryOptions): string;
  verifyImage(o: VerifyOptions): ZCodeVerifyResult;
};

export const ZCodeFill: {
  solid(color: Color): Fill;
  linear(colors: Color[], options?: { angle?: number; positions?: number[] }): Fill;
  radial(colors: Color[], options?: { center?: [number, number]; radius?: number; positions?: number[] }): Fill;
};
export function centerImage(image: Uint8Array | Buffer, type: 'png' | 'jpeg' | 'webp' | 'svg', options?: { radius?: number; plate?: Color }): NonNullable<Style['centerImage']>;
export function grayscaleFromRgba(rgba: Uint8Array | Uint8ClampedArray, width: number, height: number): Uint8Array;
