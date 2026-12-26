#!/usr/bin/env python3
"""Writes data/catalog/marken.csv: important model lines of other makers, one row per model year.

Unlike ktm.csv these figures were NOT looked up one by one. They are approximate values, so every row is marked `all` = estimated.
Format: brand | model | first-last year | ccm | strokes | cylinders | PS | ready-to-ride kg | seat mm | wheelbase mm | gears | category
"""
import pathlib
T = """
Honda|CR 125 R|2000-2007|125|2|1|39|95|945|1465|5|Motocross
Honda|CR 250 R|2000-2007|249|2|1|54|104|940|1485|5|Motocross
Honda|CRF 250 R|2004-2026|249|4|1|43|106|955|1485|5|Motocross
Honda|CRF 450 R|2002-2026|449|4|1|56|111|960|1485|5|Motocross
Honda|CRF 450 L|2019-2026|449|4|1|42|131|940|1500|6|Enduro
Honda|CRF 1000 L Africa Twin|2016-2019|998|4|2|95|232|870|1575|6|Adventure
Honda|CRF 1100 L Africa Twin|2020-2026|1084|4|2|102|226|870|1575|6|Adventure
Honda|XL 750 Transalp|2023-2026|755|4|2|92|208|850|1560|6|Adventure
Honda|CB 650 R|2019-2026|649|4|4|95|203|810|1450|6|Naked
Honda|CB 750 Hornet|2023-2026|755|4|2|92|190|795|1420|6|Naked
Honda|CBR 600 RR|2003-2017|599|4|4|118|187|820|1375|6|Superbike
Honda|CBR 1000 RR|2004-2019|999|4|4|178|199|831|1405|6|Superbike
Honda|CBR 1000 RR-R|2020-2026|999|4|4|217|201|830|1455|6|Superbike
Yamaha|YZ 125|2000-2026|125|2|1|38|95|975|1445|6|Motocross
Yamaha|YZ 250|2000-2026|249|2|1|53|104|970|1480|5|Motocross
Yamaha|YZ 250 F|2001-2026|249|4|1|43|106|970|1475|5|Motocross
Yamaha|YZ 450 F|2003-2026|449|4|1|58|110|965|1480|5|Motocross
Yamaha|WR 250 F|2001-2026|249|4|1|38|115|955|1475|6|Enduro
Yamaha|WR 450 F|2003-2026|449|4|1|50|121|955|1480|5|Enduro
Yamaha|MT-07|2014-2026|689|4|2|74|184|805|1400|6|Naked
Yamaha|MT-09|2014-2026|890|4|3|118|190|825|1430|6|Naked
Yamaha|MT-10|2016-2026|998|4|4|163|212|830|1405|6|Naked
Yamaha|Tenere 700|2019-2026|689|4|2|73|205|875|1595|6|Adventure
Yamaha|YZF-R6|2003-2020|599|4|4|120|189|845|1380|6|Superbike
Yamaha|YZF-R1|2000-2026|998|4|4|190|200|840|1405|6|Superbike
Kawasaki|KX 125|2000-2007|125|2|1|38|95|940|1470|6|Motocross
Kawasaki|KX 250|2004-2026|249|4|1|44|106|950|1480|5|Motocross
Kawasaki|KX 450|2006-2026|449|4|1|57|111|955|1485|5|Motocross
Kawasaki|Z 650|2017-2026|649|4|2|68|187|790|1410|6|Naked
Kawasaki|Z 900|2017-2026|948|4|4|125|212|800|1450|6|Naked
Kawasaki|Versys 650|2007-2026|649|4|2|67|216|840|1415|6|Adventure
Kawasaki|Ninja ZX-6R|2000-2026|636|4|4|126|195|830|1400|6|Superbike
Kawasaki|Ninja ZX-10R|2004-2026|998|4|4|200|206|830|1440|6|Superbike
Suzuki|RM 125|2000-2008|125|2|1|38|95|950|1455|6|Motocross
Suzuki|RM 250|2000-2008|249|2|1|52|104|950|1470|5|Motocross
Suzuki|RM-Z 250|2004-2026|249|4|1|41|106|950|1475|5|Motocross
Suzuki|RM-Z 450|2005-2026|449|4|1|56|112|955|1480|5|Motocross
Suzuki|DR-Z 400 SM|2005-2009|398|4|1|40|145|890|1460|5|Supermoto
Suzuki|SV 650|2000-2026|645|4|2|74|197|785|1445|6|Naked
Suzuki|GSX-S 1000|2015-2026|999|4|4|150|212|810|1460|6|Naked
Suzuki|V-Strom 650|2004-2026|645|4|2|70|214|835|1560|6|Adventure
Suzuki|GSX-R 600|2001-2017|599|4|4|122|190|810|1390|6|Superbike
Suzuki|GSX-R 750|2000-2026|750|4|4|148|193|810|1395|6|Superbike
Suzuki|GSX-R 1000|2001-2026|999|4|4|188|203|815|1415|6|Superbike
Husqvarna|TE 250|2014-2026|249|2|1|50|109|955|1482|6|Enduro
Husqvarna|TE 300|2014-2026|293|2|1|54|109|955|1482|6|Enduro
Husqvarna|FE 250|2014-2026|249|4|1|39|111|960|1482|6|Enduro
Husqvarna|FE 350|2014-2026|349.7|4|1|47|112|960|1482|6|Enduro
Husqvarna|FE 450|2014-2026|449|4|1|54|114|960|1482|6|Enduro
Husqvarna|FE 501|2014-2026|510|4|1|61|114|960|1482|6|Enduro
Husqvarna|TC 125|2014-2026|125|2|1|39|94|950|1475|6|Motocross
Husqvarna|FC 450|2014-2026|449|4|1|60|107|950|1485|5|Motocross
Husqvarna|701 Supermoto|2015-2025|693|4|1|74|158|890|1470|6|Supermoto
GasGas|EC 250|2000-2026|249|2|1|49|109|950|1482|6|Enduro
GasGas|EC 300|2000-2026|294|2|1|53|109|950|1482|6|Enduro
GasGas|MC 450 F|2021-2026|449|4|1|60|107|950|1485|5|Motocross
GasGas|TXT Pro 300|2004-2026|294|2|1|22|69|650|1325|6|Trial
Beta|RR 250|2013-2026|249|2|1|48|110|935|1482|6|Enduro
Beta|RR 300|2013-2026|293|2|1|52|110|935|1482|6|Enduro
Beta|RR 350|2011-2026|349|4|1|45|114|940|1490|6|Enduro
Beta|RR 480|2015-2026|478|4|1|54|115|940|1490|6|Enduro
Beta|Evo 300|2009-2026|298|2|1|22|70|660|1305|5|Trial
Sherco|300 SE|2014-2026|293|2|1|52|109|950|1480|6|Enduro
Sherco|300 SEF|2012-2026|304|4|1|42|112|950|1480|6|Enduro
Sherco|450 SEF|2015-2026|449|4|1|53|116|950|1490|6|Enduro
Montesa|Cota 4RT|2005-2026|260|4|1|20|76|650|1320|5|Trial
TM Racing|EN 300|2000-2026|293|2|1|53|110|945|1480|6|Enduro
TM Racing|SMX 450|2005-2026|449|4|1|60|110|910|1470|5|Supermoto
BMW|F 800 GS|2008-2018|798|4|2|85|214|880|1578|6|Adventure
BMW|R 1200 GS|2004-2018|1170|4|2|115|238|850|1507|6|Adventure
BMW|R 1250 GS|2019-2023|1254|4|2|136|249|850|1514|6|Adventure
BMW|R 1300 GS|2024-2026|1300|4|2|145|237|850|1518|6|Adventure
BMW|S 1000 R|2014-2026|999|4|4|165|202|820|1445|6|Naked
BMW|S 1000 RR|2010-2026|999|4|4|205|199|825|1440|6|Superbike
Ducati|Monster 821|2014-2020|821|4|2|109|206|800|1480|6|Naked
Ducati|Streetfighter V4|2020-2026|1103|4|4|208|200|845|1488|6|Naked
Ducati|Multistrada V4|2021-2026|1158|4|4|170|240|850|1567|6|Adventure
Ducati|Hypermotard 950|2019-2025|937|4|2|114|200|870|1493|6|Supermoto
Ducati|1199 Panigale|2012-2014|1198|4|2|195|188|825|1437|6|Superbike
Ducati|Panigale V4|2018-2026|1103|4|4|214|198|835|1469|6|Superbike
Aprilia|RS 660|2021-2026|659|4|2|100|183|820|1370|6|Superbike
Aprilia|Tuono V4|2011-2026|1077|4|4|175|209|825|1450|6|Naked
Aprilia|RSV4|2009-2026|1099|4|4|205|202|845|1435|6|Superbike
Aprilia|Tuareg 660|2022-2026|659|4|2|80|204|860|1525|6|Adventure
Aprilia|SXV 550|2006-2013|549|4|2|70|136|918|1495|5|Supermoto
Triumph|Street Triple 765|2017-2026|765|4|3|123|188|825|1400|6|Naked
Triumph|Speed Triple 1200|2021-2026|1160|4|3|180|198|830|1445|6|Naked
Triumph|Tiger 900|2020-2026|888|4|3|100|215|860|1555|6|Adventure
Triumph|Daytona 675|2006-2017|675|4|3|125|185|830|1390|6|Superbike
MV Agusta|Brutale 800|2013-2026|798|4|3|125|190|830|1400|6|Naked
MV Agusta|F4 1000|2005-2018|998|4|4|190|207|830|1430|6|Superbike
KTM|125 SX|2000-2026|125|2|1|39|94|950|1475|6|Motocross
KTM|250 SX-F|2006-2026|249|4|1|45|105|950|1485|5|Motocross
KTM|450 SX-F|2007-2026|449|4|1|60|108|950|1485|5|Motocross
KTM|690 SMC R|2012-2026|693|4|1|73|158|890|1470|6|Supermoto
KTM|790 Duke|2018-2026|799|4|2|100|187|825|1475|6|Naked
KTM|1290 Super Duke R|2014-2023|1301|4|2|178|205|835|1490|6|Naked
KTM|890 Adventure R|2021-2025|889|4|2|105|215|880|1528|6|Adventure
"""
rows = []
for l in T.strip().splitlines():
    b, m, ys, cc, st, cyl, ps, kg, seat, wb, g, cat = l.split("|")
    a, z = map(int, ys.split("-"))
    for y in range(a, z + 1):
        p = float(ps) * (1 - .12 * (z - y) / 26)  # older years of a long line were a little weaker
        rows.append(f"{b},{m},{m},{y},{cc},{st},{p:.0f},{int(kg) - 7},{seat},{wb},{g},{cat},all,{cyl}")
out = pathlib.Path(__file__).resolve().parent.parent / "data" / "catalog" / "marken.csv"
out.write_text("# brand,model,family,year,ccm,strokes,ps,kg,seat_mm,wheelbase_mm,gears,category,estimated,cylinders\n" + "\n".join(rows) + "\n", encoding="utf-8", newline="\n")
print(len(T.strip().splitlines()), "lines", len(rows), "model years", len({r.split(',')[0] for r in rows}), "brands")
