function show(d) { print(d, d.getHours(), d.getTime()); }
show(new Date(98,0,1,12)); show(new Date(98,6,1,12));
show(new Date(2026,11,30,17)); show(new Date(2050,0,1,12));
var d = new Date(0); print(d.toGMTString());
print(Date.UTC(98,2,31), Date.parse("Tue, 31 Mar 1998 00:00:00 GMT"));
