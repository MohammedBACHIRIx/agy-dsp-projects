#!/usr/bin/env python3
"""
Mock C2000 DSP Serial/TCP Responder
Simulates a C2000 DSP running firmware with direct memory read/write protocol support.
Allows developers to test their LabVIEW driver without physical hardware.
"""
import sys
import time
import socket
import struct
import argparse

# Simulated 16-bit word-addressable memory map of C2000 DSP
# Memory is represented as {address_32bit: uint16_value}
# C28x float representation of 12.5 (0x41480000):
#   - Address 0x0000C014: 0x0000 (Low Word)
#   - Address 0x0000C015: 0x4148 (High Word)
simulated_memory = {
    0x0000C014: 0x0000, # ctrl_gain_Kp (Low word of 12.5f)
    0x0000C015: 0x4148, # ctrl_gain_Kp (High word of 12.5f)
    0x0000C016: 0x0000, # system_state (Low word of 0)
    0x0000C017: 0x0000, # system_state (High word of 0)
    0x0000C018: 0x0FA0, # analog_feedback_Raw (16-bit int: 4000)
}

def calculate_checksum(data):
    """Simple 8-bit checksum: sum of all bytes modulo 256"""
    return sum(data) & 0xFF

def process_packet(packet):
    """
    Parses request packet and returns response payload
    Format: [START_BYTE (0xAA)][CMD][ADDR_31_24][ADDR_23_16][ADDR_15_8][ADDR_7_0][LEN_15_8][LEN_7_0][...DATA...][CHECKSUM]
    """
    if len(packet) < 9:
        print("Error: Packet too short.")
        return None
        
    start_byte = packet[0]
    cmd = packet[1]
    
    if start_byte != 0xAA:
        print(f"Error: Invalid start byte 0x{start_byte:02X}")
        return None
        
    # Extract 32-bit Address (Big-Endian in packet transmission)
    addr = struct.unpack(">I", packet[2:6])[0]
    # Extract 16-bit Length (number of 16-bit words)
    length = struct.unpack(">H", packet[6:8])[0]
    
    # Verify Checksum
    expected_checksum = packet[-1]
    actual_checksum = calculate_checksum(packet[:-1])
    if expected_checksum != actual_checksum:
        print(f"Error: Checksum mismatch. Expected 0x{expected_checksum:02X}, calculated 0x{actual_checksum:02X}")
        return None
        
    print(f"Parsed Packet: CMD=0x{cmd:02X}, ADDR=0x{addr:08X}, WORDS={length}")
    
    if cmd == 0x01: # READ COMMAND
        # Read from simulated memory
        payload = bytearray()
        for offset in range(length):
            target_addr = addr + offset
            val = simulated_memory.get(target_addr, 0x0000)
            payload.extend(struct.pack(">H", val))
            
        header = bytearray([0x55, 0x01])
        response = header + payload
        checksum = calculate_checksum(response)
        response.append(checksum)
        return response
        
    elif cmd == 0x02: # WRITE COMMAND
        payload_len = length * 2
        if len(packet) < 9 + payload_len:
            print("Error: Write packet payload too short.")
            return None
            
        data_bytes = packet[8:8+payload_len]
        
        # Write to simulated memory
        for offset in range(length):
            target_addr = addr + offset
            word_val = struct.unpack(">H", data_bytes[offset*2 : (offset+1)*2])[0]
            simulated_memory[target_addr] = word_val
            print(f"  Written 0x{target_addr:08X} = 0x{word_val:04X}")
            
        if addr == 0x0000C014 and length >= 2:
            low = simulated_memory[0x0000C014]
            high = simulated_memory[0x0000C015]
            float_bytes = struct.pack("<HH", low, high)
            float_val = struct.unpack("<f", float_bytes)[0]
            print(f"  >>> MOCK C2000 Float 'ctrl_gain_Kp' changed to: {float_val:.4f}")
            
        response = bytearray([0x55, 0x02, 0x00])
        checksum = calculate_checksum(response)
        response.append(checksum)
        return response
        
    else:
        print(f"Error: Unknown command 0x{cmd:02X}")
        return None

def start_tcp_server(host, port):
    """Runs a TCP loopback mock device server"""
    print(f"Starting TCP-based C2000 Mock Server on {host}:{port}")
    print("LabVIEW should connect using standard TCP/IP client VIs.")
    
    server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server_socket.bind((host, port))
    server_socket.listen(1)
    
    try:
        while True:
            print("\nWaiting for LabVIEW connection...")
            conn, addr = server_socket.accept()
            print(f"Connected by {addr}")
            
            while True:
                header = conn.recv(8)
                if not header:
                    break
                    
                cmd = header[1]
                length = struct.unpack(">H", header[6:8])[0]
                
                if cmd == 0x01: # Read
                    total_packet_len = 8 + 1
                elif cmd == 0x02: # Write
                    total_packet_len = 8 + (length * 2) + 1
                else:
                    total_packet_len = 8 + 1
                    
                remaining_bytes = total_packet_len - len(header)
                if remaining_bytes > 0:
                    payload = conn.recv(remaining_bytes)
                    packet = header + payload
                else:
                    packet = header
                    
                response = process_packet(packet)
                if response:
                    conn.sendall(response)
                    
            conn.close()
            print("Connection closed.")
    except KeyboardInterrupt:
        print("\nShutting down TCP server.")
    finally:
        server_socket.close()

def start_serial_server(port, baudrate):
    """Runs a Serial-based C2000 Mock Server using pyserial"""
    try:
        import serial
    except ImportError:
        print("Error: 'pyserial' package is required for serial mode. Run: pip install pyserial", file=sys.stderr)
        sys.exit(1)
        
    print(f"Starting Serial-based C2000 Mock Server on {port} ({baudrate} baud)")
    ser = serial.Serial(port, baudrate, timeout=1)
    
    try:
        while True:
            start = ser.read(1)
            if not start or start[0] != 0xAA:
                continue
                
            header_rest = ser.read(7)
            if len(header_rest) < 7:
                continue
                
            header = start + header_rest
            cmd = header[1]
            length = struct.unpack(">H", header[6:8])[0]
            
            if cmd == 0x01: # Read
                remaining_bytes = 1
            elif cmd == 0x02: # Write
                remaining_bytes = (length * 2) + 1
            else:
                remaining_bytes = 1
                
            payload = ser.read(remaining_bytes)
            if len(payload) < remaining_bytes:
                print("Error: Serial read timeout.")
                continue
                
            packet = header + payload
            response = process_packet(packet)
            if response:
                ser.write(response)
                
    except KeyboardInterrupt:
        print("\nShutting down Serial server.")
    finally:
        ser.close()

def main():
    parser = argparse.ArgumentParser(description="Mock C2000 DSP Responder Interface.")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--tcp", action="store_true", help="Use TCP/IP loopback server")
    group.add_argument("--serial", help="COM port name (e.g. COM4 or /dev/ttyUSB0)")
    
    parser.add_argument("--port", type=int, default=5001, help="TCP port (default 5001)")
    parser.add_argument("--host", default="127.0.0.1", help="TCP Host address (default 127.0.0.1)")
    parser.add_argument("--baud", type=int, default=115200, help="Serial Baudrate (default 115200)")
    
    args = parser.parse_args()
    
    if args.tcp:
        start_tcp_server(args.host, args.port)
    elif args.serial:
        start_serial_server(args.serial, args.baud)

if __name__ == "__main__":
    main()
