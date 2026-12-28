// The native paint batch shares a ReadingNode only if every semantic field
// and its bounds still match. Never use the activation ID alone for equality.
import { ReadingNode } from 'libmarkline.so';

const GROUP_SIZE: number = 16;
// A group removed and re-added before the next frame must get a fresh
// ForEach key; an index alone could retain a child bound to a retired group.
let nextGroupKey: number = 0;

@ObservedV2
export class ReadingGroup {
  readonly key: string;
  @Trace nodes: ReadingNode[];

  constructor(nodes: ReadingNode[]) {
    this.key = (++nextGroupKey).toString();
    this.nodes = nodes;
  }

  update(source: ReadingNode[], start: number, end: number): void {
    const current = this.nodes;
    if (current.length === end - start) {
      let i: number = 0;
      while (i < current.length && current[i] === source[start + i]) i++;
      if (i === current.length) return;
    }
    this.nodes = source.slice(start, end);
  }
}

// One tree per displayed coordinate space. Keep the group list and unchanged
// slices stable so that only dirty groups run their inner ForEach again.
@ObservedV2
export class ReadingTree {
  @Trace groups: ReadingGroup[] = [];

  update(nodes: ReadingNode[]): void {
    const count = Math.ceil(nodes.length / GROUP_SIZE);
    const old = this.groups;
    const next = count === old.length ? old : old.slice(0, count);
    for (let i = 0; i < count; i++) {
      const start = i * GROUP_SIZE;
      const end = Math.min(start + GROUP_SIZE, nodes.length);
      if (i < old.length) old[i].update(nodes, start, end);
      else next.push(new ReadingGroup(nodes.slice(start, end)));
    }
    if (next !== old) this.groups = next;
  }
}
