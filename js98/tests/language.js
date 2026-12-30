var o={a:[1,2.5,"x"],b:/r+/g, c:{d:null}}; print(o);
o.self=o; print(o);
print([3,1,2,10].sort(), [3,1,2,10].sort(function(a,b){return a-b}));
print(-1>>>0, 1<<31, 3000000000|0, 4294967296|0, 5&3, ~7);
print(0.1+0.2, 1/3, 1e21, 1e300*1e10, 0/0, 123456789012, 5e-324, (255).toString(16));
print("abc".toUpperCase(), "a-b-c".split("-"), "xaby".replace(/a(b)/,"[$1]"), "foo".charCodeAt(0));
print("John Smith".replace(/(\w+)\s(\w+)/, function(a,b,c){return c+", "+b}));
function fact(n){return n<2?1:n*fact(n-1)}
print(fact(20), fact(5));
function mk(){var n=0; return function(){return ++n}}
var f=mk(); f(); print(f());
print(fact);
print(typeof null, typeof undefinedd, typeof fact, null==void 0, null===void 0);
L: for(var i=0;i<3;i++){for(var j=0;;j++){if(j==2)continue L; if(i==2)break L; print(i,j)}}
switch(3){case 1:print("no");case 3:print("three");break;default:print("d")}
print(eval("1+1"), parseInt("0x1f"), parseInt("99999999999"), parseFloat("3.25abc"));
print("\u4e00".toLowerCase().charCodeAt(0), isNaN("x"), Math.max(1,2), Math.sqrt(2));
with(Math){print(floor(PI))}
for(var i=0;i<200000;i++){var t={a:i,b:"s"+i,c:i+.5}}
print("after gc", t.c);
