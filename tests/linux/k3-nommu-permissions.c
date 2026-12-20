// SPDX-License-Identifier: GPL-2.0-only
int main(void)
{
	static struct file file;
	vm_flags_t v;
	v = determine_vm_flags(NULL, PROT_READ + PROT_EXEC, MAP_PRIVATE, NOMMU_MAP_COPY);
	if (!k3_vm_all(&v, k3_vm_join(VM_READ, VM_EXEC)) ||
	    k3_vm_any(&v, k3_vm_join(VM_SHARED, VM_WRITE)) ||
	    !k3_vm_all(&v, k3_vm_join(VM_MAYREAD, k3_vm_join(VM_MAYWRITE, VM_MAYEXEC))))
		return -1;
	v = determine_vm_flags(&file, PROT_READ, MAP_SHARED, NOMMU_MAP_DIRECT | NOMMU_MAP_READ);
	if (!k3_vm_all(&v, k3_vm_join(VM_MAYREAD, k3_vm_join(VM_SHARED, VM_MAYSHARE))) ||
	    k3_vm_any(&v, k3_vm_join(VM_MAYWRITE, VM_MAYEXEC)))
		return -2;
	v = determine_vm_flags(&file, PROT_WRITE, MAP_PRIVATE, NOMMU_MAP_DIRECT | NOMMU_MAP_WRITE);
	if (!k3_vm_all(&v, k3_vm_join(VM_WRITE, VM_MAYWRITE)) ||
	    k3_vm_any(&v, k3_vm_join(VM_MAYREAD, VM_MAYOVERLAY)))
		return -3;
	return 42;
}
