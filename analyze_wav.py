#!/usr/bin/env python3
"""Analyze WAV file format"""
import struct
import sys

def analyze_wav(filepath):
    try:
        with open(filepath, 'rb') as f:
            # Read RIFF header
            riff = f.read(4).decode('ascii')
            file_size = struct.unpack('<I', f.read(4))[0]
            wave = f.read(4).decode('ascii')
            
            print(f"RIFF Header: {riff}")
            print(f"File Size: {file_size + 8} bytes")
            print(f"WAVE Header: {wave}")
            print()
            
            # Read fmt chunk
            while True:
                chunk_id = f.read(4)
                if len(chunk_id) < 4:
                    break
                    
                chunk_id_str = chunk_id.decode('ascii', errors='ignore')
                chunk_size = struct.unpack('<I', f.read(4))[0]
                
                if chunk_id_str == 'fmt ':
                    print("=== Format Chunk ===")
                    audio_format = struct.unpack('<H', f.read(2))[0]
                    num_channels = struct.unpack('<H', f.read(2))[0]
                    sample_rate = struct.unpack('<I', f.read(4))[0]
                    byte_rate = struct.unpack('<I', f.read(4))[0]
                    block_align = struct.unpack('<H', f.read(2))[0]
                    bits_per_sample = struct.unpack('<H', f.read(2))[0]
                    
                    format_name = {
                        1: "PCM",
                        3: "IEEE Float",
                        6: "A-law",
                        7: "μ-law",
                        65534: "EXTENSIBLE"
                    }.get(audio_format, f"Unknown ({audio_format})")
                    
                    print(f"Audio Format: {audio_format} ({format_name})")
                    print(f"Channels: {num_channels}")
                    print(f"Sample Rate: {sample_rate} Hz")
                    print(f"Byte Rate: {byte_rate}")
                    print(f"Block Align: {block_align}")
                    print(f"Bits Per Sample: {bits_per_sample}")
                    
                    # Read extra format bytes if present
                    if chunk_size > 16:
                        extra_size = struct.unpack('<H', f.read(2))[0]
                        print(f"Extra Format Bytes: {extra_size}")
                        if extra_size > 0:
                            extra_data = f.read(extra_size)
                            print(f"Extra Data: {extra_data.hex()}")
                    print()
                elif chunk_id_str == 'data':
                    print("=== Data Chunk ===")
                    print(f"Data Size: {chunk_size} bytes")
                    duration = chunk_size / byte_rate if byte_rate > 0 else 0
                    print(f"Duration: {duration:.2f} seconds")
                    break
                else:
                    # Skip other chunks
                    f.seek(chunk_size, 1)
                    
    except Exception as e:
        print(f"Error: {e}")
        import traceback
        traceback.print_exc()

if __name__ == "__main__":
    filepath = r"C:\Users\rumme\Desktop\Music\Schlog\Album 1 Stems\Give It Up Stems\Snr Top_1.wav"
    print(f"Analyzing: {filepath}\n")
    analyze_wav(filepath)
