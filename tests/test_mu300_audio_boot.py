"""Synthetic vendor_boot/FDT fixtures only; no hardware or real firmware."""
from pathlib import Path
import runpy
import struct
import unittest

M=runpy.run_path(str(Path(__file__).resolve().parents[1]/'tools/mu300_audio_boot.py'))

def tree():
    body=b'fixture-structure';strings=b'fixture-strings'
    return struct.pack('>10I',M['FDT'],56+len(body)+len(strings),56,56+len(body),40,17,16,0,len(strings),len(body))+bytes(16)+body+strings

def vendor(trees=1):
    blobs=[tree() for _ in range(trees)]
    table=bytearray(struct.pack('>8I',M['DT_TABLE'],32+32*trees+sum(map(len,blobs)),32,32,trees,32,2048,0))
    offset=32+32*trees
    for b in blobs:
        table+=struct.pack('>8I',len(b),offset,17,19,23,29,31,37);offset+=len(b)
    for b in blobs:table+=b
    output=bytearray(16384);output[:8]=b'VNDRBOOT'
    struct.pack_into('<II',output,8,4,4096)
    struct.pack_into('<II',output,2096,2128,len(table))
    output[4096:4096+len(table)]=table
    output[8192:12288]=b'\xa5'*4096
    output[-64:-60]=b'AVBf'
    struct.pack_into('>QQQ',output,len(output)-64+12,12288,12288,64)
    return bytes(output)

class BootPreparation(unittest.TestCase):
    def test_additions_preserve_dt_structure_and_are_idempotent(self):
        old=tree();regions=[(0xaf700000,0x300000),(0xafa00000,0x600000)]
        new=M['add_reservations'](old,regions)
        self.assertEqual(M['reservations'](new)[0],regions)
        self.assertEqual(M['add_reservations'](new,regions),new)
        self.assertEqual(new[88:],old[56:])

    def test_only_dt_payload_and_size_change_in_each_entry(self):
        for count in (1,2):
            old=vendor(count);new=M['prepare_vendor_boot'](old,[(0xaf700000,0x900000)])
            self.assertEqual(len(old),len(new));self.assertEqual(old[:2100],new[:2100])
            self.assertEqual(old[2104:4096],new[2104:4096]);self.assertEqual(old[8192:],new[8192:])
            for i in range(count):
                entry=4096+32+i*32
                self.assertEqual(old[entry+8:entry+32],new[entry+8:entry+32])
                size,offset=struct.unpack_from('>II',new,entry)
                self.assertEqual(M['reservations'](new[4096+offset:4096+offset+size])[0],[(0xaf700000,0x900000)])

    def test_partial_overlap_bad_alignment_and_truncation_are_rejected(self):
        ready=M['add_reservations'](tree(),[(0xaf700000,0x300000)])
        for data,regions in [(ready,[(0xaf800000,0x300000)]),(tree(),[(1,4096)]),(tree()[:50],[(4096,4096)])]:
            with self.assertRaises(ValueError):M['add_reservations'](data,regions)
        for data in (b'',vendor()[:-128]):
            with self.assertRaises(ValueError):M['prepare_vendor_boot'](data,[(4096,4096)])

if __name__=='__main__':unittest.main()
