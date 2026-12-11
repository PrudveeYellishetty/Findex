from pathlib import Path
from docx import Document
from docx.shared import Inches, Pt, RGBColor
from reportlab.pdfgen import canvas
from reportlab.lib.pagesizes import letter
from pypdf import PdfReader, PdfWriter

root = Path(__file__).resolve().parents[1]
samples = root / 'data' / 'samples'
samples.mkdir(parents=True, exist_ok=True)
(samples / 'sample.txt').write_text('Findex TXT sample\nJava multithreading and C++ document search.\nUnicode: caf\u00e9.\n', encoding='utf-8')
doc = Document()
section = doc.sections[0]
section.page_width, section.page_height = Inches(8.5), Inches(11)
section.top_margin = section.bottom_margin = section.left_margin = section.right_margin = Inches(1)
for name in ('Normal', 'Title', 'Heading 1'):
    style = doc.styles[name]
    style.font.name = 'Times New Roman'
    style.font.color.rgb = RGBColor(0, 0, 0)
    style.font.size = Pt(18 if name == 'Title' else 12)
    style.paragraph_format.line_spacing = 1.1
    style.paragraph_format.space_after = Pt(6)
doc.add_paragraph('Findex DOCX sample', 'Title')
p = doc.add_paragraph()
p.add_run('Java ')
p.add_run('multithreading').bold = True
p.add_run(' and C++ document search.')
doc.add_paragraph('Unicode: caf\u00e9. Tabs:\tfirst\tsecond.\nLine break preserved.')
table = doc.add_table(rows=2, cols=2)
table.style = 'Table Grid'
table.cell(0, 0).text = 'Data structure'
table.cell(0, 1).text = 'Purpose'
table.cell(1, 0).text = 'Hash map'
table.cell(1, 1).text = 'Fast term lookup'
doc.save(samples / 'sample.docx')
pdf = canvas.Canvas(str(samples / 'sample.pdf'), pagesize=letter, invariant=1)
pdf.setTitle('Findex PDF extraction fixture')
pdf.setFont('Times-Roman', 18)
pdf.drawString(72, 720, 'Findex PDF sample')
pdf.setFont('Times-Roman', 12)
pdf.drawString(72, 690, 'Java multithreading and C++ document search.')
pdf.showPage()
pdf.setFont('Times-Roman', 18)
pdf.drawString(72, 720, 'Second page')
pdf.setFont('Times-Roman', 12)
pdf.drawString(72, 690, 'An inverted index maps terms to documents.')
pdf.save()
fixtures = root / 'tests' / 'fixtures'
fixtures.mkdir(parents=True, exist_ok=True)
blank = PdfWriter()
blank.add_blank_page(width=612, height=792)
with (fixtures / 'blank.pdf').open('wb') as stream:
    blank.write(stream)
locked = PdfWriter()
locked.append(PdfReader(samples / 'sample.pdf'))
locked.encrypt('fixture-password')
with (fixtures / 'encrypted.pdf').open('wb') as stream:
    locked.write(stream)
print('Created three samples and two PDF edge-case fixtures.')
