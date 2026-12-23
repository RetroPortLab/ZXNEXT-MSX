import sys,glob
from PIL import Image
f=sorted(glob.glob(sys.argv[1])); n=int(sys.argv[3]) if len(sys.argv)>3 else 2; w,h=1368//n,1080//n
o=Image.new('RGB',(w*n,h*((len(f)+n-1)//n)))
for i,x in enumerate(f): o.paste(Image.open(x).resize((w,h)),((i%n)*w,(i//n)*h))
o.save(sys.argv[2])
