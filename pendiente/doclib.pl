use strict; use utf8;
sub ed { my ($f,$s)=@_; open my $i,"<:raw:utf8",$f or die $f; local $/; my $t=<$i>; close $i; $t=~s/\r\n/\n/g; $_=$t; $s->(); open my $o,">:raw:utf8",$f; print $o $_; close $o }
sub entry { my ($v,$branch,$prev,$n)=@_; ed("docs/ESTADO.md", sub {
 s/Versión en curso: \*\*\Q$prev\E\*\* \(rama `[^`]*`\)/Versión en curso: **$v** (rama `$branch`)/ or die "cabecera $v";
 s/(- \*\*\Q$prev\E, [^\n]*\n)/$1$n\n/ or die "entrada $v"; }); }
1;
