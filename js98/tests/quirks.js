// Authentic 1998 behaviour that js98 deliberately preserves.
print(.5, 0.25 + 0.5);                     // no leading zero
print(-1 >>> 0);                           // ECMA says 4294967295
print(4294967296 | 0);                     // ECMA says 0
var n = 0; for (var k in {x:1, y:2, z:3}) n++;
print(n);                                  // right side re-evaluated each time
var err = 0;
print([1,2,3], {a:1});                     // source-like toString in 1.2+
var s = "a,b"; print(s.split(","));
