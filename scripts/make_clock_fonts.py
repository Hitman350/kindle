"""Makes the four digit fonts of the page 1 clock: fixed weight, digits only. Run from the project folder."""
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.subset import Subsetter
D = 'research/clock/3-fonts/'
for src, axes, out in [('gloock/Gloock-Regular.ttf', None, 'Gloock'), ('righteous/Righteous-Regular.ttf', None, 'Righteous'),
                       ('archivo/Archivo[wdth,wght].ttf', dict(wght=900, wdth=70), 'Archivo'), ('rokkitt/Rokkitt[wght].ttf', dict(wght=800), 'Rokkitt')]:
    f = TTFont(D+src)
    if axes: f = instantiateVariableFont(f, axes)
    s = Subsetter(); s.populate(text='0123456789'); s.subset(f); f.save(f'assets/dash/digits_{out}.ttf')
