// Run with Node from any directory. The GPU atlas stacks the eight forms along Z.
import {writeFileSync} from 'node:fs';
import {buildForm} from './forms.mjs';
import {clouds} from './library.mjs';
const atlas = Object.keys(clouds).map((id, i) => {
  if (clouds[id].kind !== i) throw Error('Atlas order must match shader kind');
  return buildForm(id, 18).data;
});
writeFileSync(new URL('../../assets/clouds/forms.dat', import.meta.url), Buffer.concat(atlas));
