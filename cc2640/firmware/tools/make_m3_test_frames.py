"""Generate native M3 full baseline and red-preserving B/W transition frames."""
import argparse,sys
from pathlib import Path
FW=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(FW))
from host.wire import Frame

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=FW/'dist/m3-experimental/test-frames')
    args=parser.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    bw=bytearray([255]*2756);red=bytearray(2756)
    for row in range(64):
        for xbyte in range(13):
            offset=row*13+xbyte
            if row<24:bw[offset]=0;red[offset]=255
            elif row>=32:bw[offset]=0xFF if (row//8+xbyte)%2 else 0
    base=Frame(104,212,bytes(bw),bytes(red))
    black=base.rectangle(16,112,32,24,True)
    white=black.rectangle(16,112,32,24,False)
    assert white==base and black.red==base.red and black.bw!=base.bw
    for name,frame in (('baseline',base),('black-block',black),('return-white',white)):
        frame.save(args.output/(name+'.json'))
    print('M3 frames:',args.output)
    print('Native block x=16, row=112, size=32x24; red/checkerboard remain identical.')
if __name__=='__main__':main()
