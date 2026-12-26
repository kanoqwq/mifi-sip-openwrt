#!/usr/bin/env python3
"""Prepare a plugin-owned memory-reservation candidate; never flash a device.

Keep the selected slot's vendor ramdisk, DT properties, bootconfig and AVB
footer byte-for-byte. Only the DT table's embedded FDT reservation maps and
their size/offset metadata change. The existing unsigned/custom-boot trust
arrangement remains necessary: this does not create a valid AVB signature.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

FDT=0xd00dfeed
DT_TABLE=0xd7b7ab1e

def align(n,page):return (n+page-1)//page*page

def reservations(blob):
    if len(blob)<40:raise ValueError('Truncated FDT header')
    magic,total,structure,strings,reserve,version,last,cpu,string_size,struct_size=struct.unpack_from('>10I',blob)
    if magic!=FDT or version!=17 or last>17 or total!=len(blob) or reserve%8 or reserve<40:
        raise ValueError('Unsupported FDT header')
    if not reserve<structure<=strings or structure+struct_size>strings or strings+string_size>total:
        raise ValueError('Overlapping FDT sections')
    result=[];offset=reserve
    while offset+16<=structure:
        start,size=struct.unpack_from('>QQ',blob,offset)
        if start==size==0:return result,offset
        if size==0 or start+size>1<<64:raise ValueError('Invalid FDT reservation')
        result.append((start,size));offset+=16
    raise ValueError('Unterminated FDT reservation table')

def add_reservations(blob,regions):
    existing,terminator=reservations(blob)
    added=[]
    for start,size in regions:
        if start==0 or size<=0 or start%4096 or size%4096 or start+size>1<<32:
            raise ValueError('Audio reservation must be a nonzero page-aligned DDR32 range')
        if any(a<=start and start+size<=a+b for a,b in existing):continue
        if any(start<a+b and a<start+size for a,b in existing+added):
            raise ValueError('Partial overlap with an existing FDT reservation')
        added.append((start,size))
    if not added:return blob
    insertion=b''.join(struct.pack('>QQ',*r) for r in added)
    output=bytearray(blob[:terminator]+insertion+blob[terminator:])
    struct.pack_into('>I',output,4,len(output))
    for field in (8,12):
        old=struct.unpack_from('>I',blob,field)[0]
        struct.pack_into('>I',output,field,old+len(insertion))
    after,_=reservations(output)
    if after!=existing+added:raise ValueError('FDT reservation verification failed')
    # Structure/string payloads, including all GPIO/power/clock bindings,
    # remain exactly the original bytes after the shifted reservation map.
    if output[terminator+len(insertion):]!=blob[terminator:]:raise ValueError('FDT payload changed')
    return bytes(output)

def prepare_vendor_boot(original,regions):
    if len(original)<4096 or original[:8]!=b'VNDRBOOT' or struct.unpack_from('<I',original,8)[0]!=4:
        raise ValueError('Expected a vendor_boot v4 image')
    page=struct.unpack_from('<I',original,12)[0]
    if page not in (4096,8192,16384):raise ValueError('Unsupported vendor_boot page size')
    ramdisk=struct.unpack_from('<I',original,24)[0]
    header,dt_size=struct.unpack_from('<II',original,2096)
    if header<2128 or header>page:raise ValueError('Invalid vendor_boot header size')
    offset=align(header,page)+align(ramdisk,page)
    if offset+align(dt_size,page)>len(original)-64:raise ValueError('DT section outside image')
    if original[-64:-60]!=b'AVBf':raise ValueError('Missing AVB footer')
    original_size,avb_offset,avb_size=struct.unpack_from('>QQQ',original,len(original)-64+12)
    if original_size<offset+align(dt_size,page) or not original_size<=avb_offset or avb_offset+avb_size>len(original)-64:
        raise ValueError('Invalid AVB footer bounds')
    table=original[offset:offset+dt_size]
    if len(table)<32:raise ValueError('Truncated DT table')
    magic,total,hs,es,count,entries,dt_page,version=struct.unpack_from('>8I',table)
    if magic!=DT_TABLE or total!=len(table) or hs<32 or es<32 or not 1<=count<=64 or entries<hs or entries+count*es>total:
        raise ValueError('Invalid DT table')
    output=bytearray(table[:entries+count*es]);spans=[];trees=[]
    for i in range(count):
        size,start=struct.unpack_from('>II',table,entries+i*es)
        if start<entries+count*es or start+size>total:raise ValueError('DT entry outside payload')
        if any(start<a+b and a<start+size and (a,b)!=(start,size) for a,b in spans):
            raise ValueError('Overlapping DT entries')
        spans.append((start,size));trees.append(add_reservations(table[start:start+size],regions))
    for i,tree in enumerate(trees):
        output+=b'\0'*(align(len(output),8)-len(output))
        start=len(output);output+=tree
        struct.pack_into('>II',output,entries+i*es,len(tree),start)
    struct.pack_into('>I',output,4,len(output))
    # Do not relocate vendor ramdisk tables, bootconfig or AVB data. A
    # candidate that does not fit existing DT section slack is not generated.
    capacity=align(dt_size,page)
    if len(output)>capacity:raise ValueError('Not enough existing DT section padding')
    result=bytearray(original)
    result[offset:offset+capacity]=output+b'\0'*(capacity-len(output))
    struct.pack_into('<I',result,2100,len(output))
    if result[:2100]!=original[:2100] or result[2104:offset]!=original[2104:offset] or result[offset+capacity:]!=original[offset+capacity:]:
        raise ValueError('Unexpected change outside DT section metadata/payload')
    return bytes(result)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--region',action='append',required=True,help='START:SIZE in bytes (hex accepted); from reviewed device/firmware evidence')
    args=parser.parse_args()
    if not args.input.is_file() or args.output.exists():raise ValueError('Use a regular input dump and a new output path')
    regions=[tuple(int(n,0) for n in item.split(':')) for item in args.region]
    if any(len(r)!=2 for r in regions):raise ValueError('Expected START:SIZE')
    original=args.input.read_bytes();candidate=prepare_vendor_boot(original,regions)
    with args.output.open('xb') as f:f.write(candidate)
    report={'read_only_device':True,'flashed':False,'avb_resigned':False,'input_sha256':hashlib.sha256(original).hexdigest(),
        'candidate_sha256':hashlib.sha256(candidate).hexdigest(),'regions':regions,'bytes':len(candidate)}
    args.output.with_suffix(args.output.suffix+'.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
