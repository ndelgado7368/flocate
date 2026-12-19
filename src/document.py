"""Optional plain-text converters for flocate, using only Python's standard library."""
import mailbox
import re
import sys
from email import policy
from email.parser import BytesParser
from html.parser import HTMLParser
from xml.etree import ElementTree
from zipfile import ZipFile


class BodyText(HTMLParser):
    hidden = 0

    def handle_starttag(self, tag, attrs):
        if tag in ("head", "script", "style"):
            self.hidden += 1

    def handle_endtag(self, tag):
        if tag in ("head", "script", "style"):
            self.hidden = max(0, self.hidden - 1)

    def handle_data(self, data):
        if not self.hidden:
            print(data)


def mail_body(message):
    body = message.get_body(preferencelist=("plain", "html"))
    if body is None:
        return
    if body.get_content_type() == "text/html":
        parser = BodyText()
        parser.feed(body.get_content())
        parser.close()
    else:
        print(body.get_content())


def xml(archive, name):
    if archive.getinfo(name).file_size > 64 * 1024 * 1024:
        raise ValueError("document part too large")
    root = ElementTree.fromstring(archive.read(name))
    for element in root.iter():
        element.tag = element.tag.split("}")[-1]
    return root


def text(element):
    return "".join(node.text or "" for node in element.iter("t"))


def office(path, extension):
    with ZipFile(path) as archive:
        strings = []
        if extension == "xlsx" and "xl/sharedStrings.xml" in archive.namelist():
            strings = [text(item) for item in xml(archive, "xl/sharedStrings.xml")]
        pattern = r"ppt/slides/slide(\d+)\.xml" if extension == "pptx" else r"xl/worksheets/sheet(\d+)\.xml"
        parts = [name for name in archive.namelist() if re.fullmatch(pattern, name)]
        for name in sorted(parts, key=lambda name: int(re.fullmatch(pattern, name)[1])):
            root = xml(archive, name)
            if extension == "pptx":
                for paragraph in root.iter("p"):
                    print(text(paragraph))
                continue
            for row in root.iter("row"):
                values = []
                for cell in row.findall("c"):
                    value = cell.findtext("v", "")
                    if cell.get("t") == "s":
                        value = strings[int(value)]
                    elif cell.get("t") == "inlineStr":
                        value = text(cell)
                    values.append(value)
                print("\t".join(values))


path = sys.argv[1]
extension = path.rsplit(".", 1)[-1].lower()
parser = BytesParser(policy=policy.default)
if extension == "eml":
    with open(path, "rb") as source:
        mail_body(parser.parse(source))
elif extension == "mbox":
    for message in mailbox.mbox(path, factory=parser.parse, create=False):
        mail_body(message)
else:
    office(path, extension)
