#!/usr/bin/env python3
"""
TI C2000 MAP File Parser
Parses TI Compiler Linker MAP files to map symbol names to their memory addresses.
"""
import re
import sys
import json
import argparse

def parse_map_file(map_file_path):
    """
    Parses a TI Linker MAP file and returns a dictionary of {symbol_name: hex_address_string}
    """
    symbols = {}
    
    # Regular expression to match TI MAP file symbol listings:
    # Example format:
    # 0000c014   _ctrl_gain_Kp
    # or
    # 0000c014   ctrl_gain_Kp
    symbol_pattern = re.compile(r'^([0-9a-fA-F]{8})\s+(_?[\w_]+)\s*$')
    
    in_global_symbols_section = False
    
    try:
        with open(map_file_path, 'r', encoding='utf-8', errors='ignore') as f:
            for line in f:
                line_str = line.strip()
                
                # Detect the start of the Global Symbols section
                if "GLOBAL SYMBOLS:" in line_str:
                    in_global_symbols_section = True
                    continue
                
                # If we are in the section, parse the lines
                if in_global_symbols_section:
                    if line_str.startswith("------") or not line_str:
                        continue
                    
                    if ":" in line_str and not line_str.startswith("GLOBAL SYMBOLS"):
                        if "SECTION ALLOCATION MAP" in line_str:
                            in_global_symbols_section = False
                            continue
                    
                    match = symbol_pattern.match(line_str)
                    if match:
                        address_str = "0x" + match.group(1).upper()
                        raw_symbol = match.group(2)
                        
                        # Strip leading underscore if it exists (COFF symbol prefix)
                        clean_symbol = raw_symbol[1:] if raw_symbol.startswith('_') else raw_symbol
                        
                        symbols[clean_symbol] = address_str
                        # Also keep raw symbol to be safe
                        symbols[raw_symbol] = address_str
                        
    except Exception as e:
        print(f"Error reading map file: {e}", file=sys.stderr)
        return {}
        
    return symbols

def main():
    parser = argparse.ArgumentParser(description="Parse TI Compiler Map File for Symbol Address Resolution.")
    parser.add_argument("map_file", help="Path to the TI C2000 .map file")
    parser.add_argument("--symbol", help="Lookup a specific symbol address")
    parser.add_argument("--json", action="store_true", help="Output all symbols as JSON")
    
    args = parser.parse_args()
    
    symbols = parse_map_file(args.map_file)
    
    if not symbols:
        print("No symbols parsed. Verify file format.")
        sys.exit(1)
        
    if args.symbol:
        addr = symbols.get(args.symbol)
        if addr:
            print(f"{args.symbol} = {addr}")
        else:
            print(f"Symbol '{args.symbol}' not found.", file=sys.stderr)
            sys.exit(1)
    elif args.json:
        print(json.dumps(symbols, indent=2))
    else:
        print(f"Successfully parsed {len(symbols)} symbols. Example symbols:")
        count = 0
        for name, addr in symbols.items():
            if not name.startswith('_'):  # Only print clean symbols in preview
                print(f"  {name}: {addr}")
                count += 1
                if count >= 15:
                    break

if __name__ == "__main__":
    main()
